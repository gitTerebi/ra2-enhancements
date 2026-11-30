#pragma once

enum { WWKEY_RELEASE = 0x800 };

void InstallCampaignSpeed();
void InstallQueueBatch();
void InstallSelectVoice();
void InstallHealerEscort();
void InstallHealerTargets();
void InstallRangedGuard();
void InstallRangedGuardDiag();
void InstallQuickSave();
void InstallMissionSaveName();
void InstallLoadUnlock();
void InstallCommands();
void InstallAttackMove();
void InstallMenuResolution();

void StepSpeed(int dir);
bool SinglePlayerMode();

bool CommandsReady();
const char *KeyboardIni();

void QueueQuickSave();
void QueueQuickLoad();

void ForgetEscorts();

void ArmAttackMove();
