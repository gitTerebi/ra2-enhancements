import csv
import hashlib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, ".."))
CSV_PATH = os.path.join(HERE, "symbols.csv")
GAME_DIR = os.environ.get("RA2_GAME_DIR", os.path.normpath(os.path.join(REPO, "..", "..")))
TOOLS = os.environ.get("CLAUDE_TOOLS", r"C:\Users\somtam\.claude\tools")
PROJ_DIR = os.environ.get("RA2_GHIDRA_PROJECT", r"C:\Users\somtam\CLAUDE~1\tools\ghidra-projects\ra2")
PROJ_NAME = "ra2"
EXES = {
    "game": ("game.exe", "73288c03b58d370be268ca6d156b4e33bfdb2066dc980359467d8852ff3b00df"),
    "gamemd": ("gamemd.exe", "3e81a61775d2745d1dabe397325ef663cd994ffc194da4e998e3bf5d2d308600"),
}
SOURCE_DIRS = ["ra2enhancements/src", "hwcursor/src", "ra2video/src", "shared"]
BOUNDS_PATH = os.path.join(REPO, "shared", "hookbounds.h")
GENERATED = {os.path.basename(BOUNDS_PATH)}
FIELDS = ["name", "kind", "game", "gamemd", "signature", "status", "used_by", "note"]
KINDS = ("func", "global", "table", "code", "patch", "field")
LABEL_KINDS = ("func", "global", "table")
STATUSES = ("seen", "understood", "patched")
IMAGE_BASE = 0x400000
HEX = re.compile(r"^0x[0-9a-f]+$")


def read_rows():
    with open(CSV_PATH, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def sort_key(r):
    va = r["gamemd"] or r["game"]
    return (r["kind"] == "field", int(va, 16) if va else 0, r["name"])


def write_rows(rows):
    rows.sort(key=sort_key)
    with open(CSV_PATH, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS, lineterminator="\n")
        w.writeheader()
        w.writerows(rows)


def exe_path(key):
    return os.path.join(GAME_DIR, EXES[key][0])


def check_exe(key):
    with open(exe_path(key), "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != EXES[key][1]:
        sys.exit("%s hash %s does not match the pinned build; every address would be wrong" % (EXES[key][0], digest))


def image_end(key):
    with open(exe_path(key), "rb") as f:
        data = f.read(0x400)
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    return IMAGE_BASE + struct.unpack_from("<I", data, pe + 0x18 + 0x38)[0]


def start_ghidra():
    os.environ.setdefault("GHIDRA_INSTALL_DIR", os.path.join(TOOLS, "ghidra_12.1.3_PUBLIC"))
    os.environ.setdefault("JAVA_HOME", os.path.join(TOOLS, "jdk-21"))
    import pyghidra

    pyghidra.start()


def open_project():
    from ghidra.base.project import GhidraProject
    from ghidra.framework.model import ProjectLocator

    if ProjectLocator(PROJ_DIR, PROJ_NAME).exists():
        return GhidraProject.openProject(PROJ_DIR, PROJ_NAME, True)
    os.makedirs(PROJ_DIR, exist_ok=True)
    return GhidraProject.createProject(PROJ_DIR, PROJ_NAME, False)


def open_program(project, key):
    from ghidra.app.script import GhidraScriptUtil
    from ghidra.program.flatapi import FlatProgramAPI
    from ghidra.program.util import GhidraProgramUtilities
    from java.io import File

    prog_name = EXES[key][0]
    program = None
    if project.getRootFolder().getFile(prog_name):
        program = project.openProgram("/", prog_name, False)
    if program is None:
        program = project.importProgram(File(exe_path(key)))
        project.saveAs(program, "/", prog_name, True)
    flat = FlatProgramAPI(program)
    if GhidraProgramUtilities.shouldAskToAnalyze(program):
        GhidraScriptUtil.acquireBundleHostReference()
        try:
            flat.analyzeAll(program)
            GhidraProgramUtilities.markProgramAnalyzed(program)
        finally:
            GhidraScriptUtil.releaseBundleHostReference()
    return program, flat


def set_comment(program, addr, kind, text):
    from ghidra.program.model.listing import CommentType

    program.getListing().setComment(addr, getattr(CommentType, kind), text or None)


def data_type_for(signature):
    from ghidra.program.model.data import (ByteDataType, DoubleDataType, FloatDataType, IntegerDataType,
                                           ShortDataType, UnsignedIntegerDataType)

    simple = {"float": FloatDataType.dataType, "double": DoubleDataType.dataType, "short": ShortDataType.dataType,
              "int": IntegerDataType.dataType, "DWORD": UnsignedIntegerDataType.dataType,
              "bool": ByteDataType.dataType, "BYTE": ByteDataType.dataType}
    return simple.get(signature.strip())


def apply_program(program, flat, key, rows):
    from ghidra.program.model.symbol import SourceType

    counts = {"functions": 0, "labels": 0, "typed": 0, "instruction comments": 0}
    fm = program.getFunctionManager()
    tx = program.startTransaction("apply symbols.csv")
    try:
        for r in rows:
            if not r[key] or r["kind"] == "field":
                continue
            addr = flat.toAddr(int(r[key], 16))
            parts = [p for p in (r["signature"], r["note"], "used by " + r["used_by"] if r["used_by"] else "") if p]
            text = "[%s] %s" % (r["status"], " | ".join(parts))
            if r["kind"] == "func":
                f = fm.getFunctionAt(addr) or flat.createFunction(addr, r["name"])
                if f is None:
                    flat.createLabel(addr, r["name"], True, SourceType.USER_DEFINED)
                    counts["labels"] += 1
                else:
                    f.setName(r["name"], SourceType.USER_DEFINED)
                    counts["functions"] += 1
                set_comment(program, addr, "PLATE", text)
            elif r["kind"] in ("global", "table"):
                flat.createLabel(addr, r["name"], True, SourceType.USER_DEFINED)
                counts["labels"] += 1
                set_comment(program, addr, "PLATE", text)
                dt = data_type_for(r["signature"]) if r["kind"] == "global" and r["signature"] else None
                if dt is not None:
                    flat.clearListing(addr, addr.add(dt.getLength() - 1))
                    flat.createData(addr, dt)
                    counts["typed"] += 1
            else:
                set_comment(program, addr, "EOL", "RA2E %s %s: %s" % (r["kind"], r["name"], r["note"]))
                counts["instruction comments"] += 1
    finally:
        program.endTransaction(tx, True)
    return counts


def apply():
    for key in EXES:
        check_exe(key)
    rows = read_rows()
    start_ghidra()
    project = open_project()
    try:
        for key in EXES:
            program, flat = open_program(project, key)
            counts = apply_program(program, flat, key, rows)
            project.save(program)
            project.close(program)
            print("%s: %s" % (EXES[key][0], ", ".join("%s %d" % kv for kv in counts.items())))
    finally:
        project.close()


def export():
    rows = read_rows()
    start_ghidra()
    from ghidra.program.model.symbol import SourceType, SymbolType

    by_name = {r["name"]: r for r in rows}
    renamed, paired, added = [], [], []
    project = open_project()
    try:
        for key in EXES:
            program, _ = open_program(project, key)
            by_addr = {}
            for r in rows:
                if r[key] and r["kind"] in LABEL_KINDS:
                    by_addr.setdefault(int(r[key], 16), []).append(r)
            for sym in program.getSymbolTable().getAllSymbols(True):
                if sym.getSource() != SourceType.USER_DEFINED or not sym.isPrimary() or sym.isExternal():
                    continue
                if sym.getSymbolType() not in (SymbolType.FUNCTION, SymbolType.LABEL):
                    continue
                if not sym.getAddress().isMemoryAddress():
                    continue
                va = int(sym.getAddress().getOffset())
                name = str(sym.getName())
                is_func = sym.getSymbolType() == SymbolType.FUNCTION
                match = [r for r in by_addr.get(va, []) if (r["kind"] == "func") == is_func]
                if match:
                    if match[0]["name"] != name and name not in by_name:
                        renamed.append("%s %#x %s -> %s" % (key, va, match[0]["name"], name))
                        del by_name[match[0]["name"]]
                        match[0]["name"] = name
                        by_name[name] = match[0]
                elif name in by_name:
                    r = by_name[name]
                    if not r[key]:
                        r[key] = "%#x" % va
                        paired.append("%s %#x %s" % (key, va, name))
                    elif int(r[key], 16) != va:
                        print("%s %s is at %#x in Ghidra but %s in the CSV; left as is" % (key, name, va, r[key]))
                else:
                    r = {f: "" for f in FIELDS}
                    r.update({"name": name, "kind": "func" if is_func else "global", key: "%#x" % va,
                              "status": "seen", "note": "added from Ghidra"})
                    rows.append(r)
                    by_name[name] = r
                    added.append("%s %#x %s" % (key, va, name))
            project.close(program)
    finally:
        project.close()
    write_rows(rows)
    print("renamed %d, paired %d, added %d" % (len(renamed), len(paired), len(added)))
    for line in renamed + paired + added:
        print("  " + line)


def source_files():
    for d in SOURCE_DIRS:
        root = os.path.join(REPO, d)
        for name in sorted(os.listdir(root)):
            if name.endswith((".cpp", ".h")) and name not in GENERATED:
                yield name, os.path.join(root, name)


def check():
    rows = read_rows()
    problems = []
    names = [r["name"] for r in rows]
    problems += ["duplicate name " + n for n in sorted({n for n in names if names.count(n) > 1})]
    for r in rows:
        if r["kind"] not in KINDS:
            problems.append("%s: kind %r" % (r["name"], r["kind"]))
        if r["status"] not in STATUSES or (r["kind"] == "patch") != (r["status"] == "patched"):
            problems.append("%s: status %r for kind %s" % (r["name"], r["status"], r["kind"]))
        if not r["game"] and not r["gamemd"]:
            problems.append("%s: no address for either exe" % r["name"])
        for key in EXES:
            if r[key] and not HEX.match(r[key]):
                problems.append("%s: %s value %r is not lowercase hex" % (r["name"], key, r[key]))
    ends = {key: image_end(key) for key in EXES}
    known = {key: {int(r[key], 16) for r in rows if r[key] and HEX.match(r[key]) and r["kind"] != "field"}
             for key in EXES}
    files = dict(source_files())
    for r in rows:
        for user in filter(None, r["used_by"].split(";")):
            if user.endswith((".cpp", ".h")) and user not in files:
                problems.append("%s: used_by names missing file %s" % (r["name"], user))
    either = known["game"] | known["gamemd"]
    lo, hi = IMAGE_BASE + 0x1000, max(ends.values())
    for name, path in files.items():
        text = open(path, encoding="utf-8", errors="replace").read()
        text = re.sub(r"//[^\n]*|/\*.*?\*/", lambda c: re.sub(r"[^\n]", " ", c.group(0)), text, flags=re.S)
        for m in re.finditer(r"\b0x([0-9A-Fa-f]{6,8})\b", text):
            va = int(m.group(1), 16)
            if lo <= va < hi and va not in either:
                line = text.count("\n", 0, m.start()) + 1
                problems.append("%s:%d: %#x has no CSV row" % (name, line, va))
    if problems:
        sys.exit("\n".join(problems))
    by_kind = {k: sum(r["kind"] == k for r in rows) for k in KINDS}
    print("rows %d (%s); both exes %d" % (len(rows), ", ".join("%s %d" % kv for kv in by_kind.items()),
                                          sum(bool(r["game"] and r["gamemd"]) for r in rows)))


class ExeImage:
    def __init__(self, key):
        with open(exe_path(key), "rb") as f:
            self.data = f.read()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        self.stamp = struct.unpack_from("<I", self.data, pe + 8)[0]
        count = struct.unpack_from("<H", self.data, pe + 6)[0]
        first = pe + 0x18 + struct.unpack_from("<H", self.data, pe + 0x14)[0]
        self.code = []
        for i in range(count):
            vsize, va, rsize, raw = struct.unpack_from("<IIII", self.data, first + 40 * i + 8)
            flags = struct.unpack_from("<I", self.data, first + 40 * i + 36)[0]
            if flags & 0x20000000:
                self.code.append((IMAGE_BASE + va, IMAGE_BASE + va + min(vsize, rsize), raw))

    def is_code(self, va):
        return any(lo <= va < hi for lo, hi, _ in self.code)

    def byte(self, va):
        for lo, hi, raw in self.code:
            if lo <= va < hi:
                return self.data[raw + va - lo]
        return None


MODRM_OPCODES = (0x8B, 0x89, 0x03, 0x2B, 0x33, 0x3B, 0x85, 0x0B, 0x23, 0x87, 0x13, 0x1B, 0x0F)


def looks_like_entry(img, va):
    b = img.byte
    p = va
    while b(p - 1) in (0x90, 0xCC) and va - p < 16:
        p -= 1
    if p == va:
        return (b(va - 1) == 0xC3 and b(va - 2) not in MODRM_OPCODES) or (b(va - 3) == 0xC2 and b(va - 1) == 0)
    return b(p - 1) == 0xC3 or b(p - 3) == 0xC2 or b(p - 5) == 0xE9 or b(p - 2) == 0xEB


def guess_bounds(img, va):
    start = va & ~15
    while img.is_code(start) and not looks_like_entry(img, start):
        start -= 16
    end = (va + 16) & ~15
    while img.is_code(end) and not looks_like_entry(img, end):
        end += 16
    return start, end


def bounds():
    for key in EXES:
        check_exe(key)
    rows = [r for r in read_rows() if r["kind"] == "patch"]
    start_ghidra()
    project = open_project()
    found = {}
    try:
        for key in EXES:
            img = ExeImage(key)
            program, flat = open_program(project, key)
            fm = program.getFunctionManager()
            ranges = {}
            for r in rows:
                if not r[key] or not img.is_code(int(r[key], 16)):
                    continue
                va = int(r[key], 16)
                f = fm.getFunctionContaining(flat.toAddr(va))
                if f is not None:
                    body = f.getBody()
                    lo, hi, guessed = body.getMinAddress().getOffset(), body.getMaxAddress().getOffset() + 1, False
                else:
                    (lo, hi), guessed = guess_bounds(img, va), True
                ranges[(int(lo), int(hi))] = guessed
            project.close(program)
            found[key] = (img.stamp, sorted(ranges.items()))
    finally:
        project.close()
    lines = ["#pragma once", "", "struct HookBounds", "{", "    DWORD stamp;",
             "    DWORD start;", "    DWORD end;", "    bool guessed;", "};", "",
             "static const HookBounds kHookBounds[] = {"]
    for key in EXES:
        stamp, ranges = found[key]
        for (lo, hi), guessed in ranges:
            lines.append("    {0x%08X, 0x%08X, 0x%08X, %s}," % (stamp, lo, hi, "true" if guessed else "false"))
    lines.append("};")
    with open(BOUNDS_PATH, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    for key in EXES:
        ranges = found[key][1]
        print("%s: %d functions, %d guessed" % (EXES[key][0], len(ranges), sum(g for _, g in ranges)))


if __name__ == "__main__":
    commands = {"apply": apply, "export": export, "check": check, "bounds": bounds}
    if len(sys.argv) != 2 or sys.argv[1] not in commands:
        sys.exit("usage: ghidra_sync.py apply|export|check|bounds")
    commands[sys.argv[1]]()
