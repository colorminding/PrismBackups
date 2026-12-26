# PrismBackups for Windows x64

This independent build checks colorminding/PrismBackups releases. Stock Prism installations keep using their original feed. Install the custom build once to switch. Close Prism and Minecraft before switching builds. The installer uses Prism's standard locations. For isolated testing, extract the portable package to a new folder.

## Backups

Open Edit Instance > Backups. Close Minecraft, click Create backup, and enter a label. Each ZIP contains the whole instance, including any existing backups inside it. Archives are unencrypted and may contain private data. Keep them private and check free disk space. Change folder selects a shared destination for future backups. Use default switches back to %LOCALAPPDATA%/PrismBackups. Previous folders remain in history while connected. Hover over a backup to see its path. Each instance has its own folder.

Restore replaces the whole instance. Shut down all games, ensure there is room for the unpacked backup, and confirm. Prism closes after verification. Reopen the same launcher to finish. The instance folder, name, UUID, group and backup history stay the same. The previous folder goes to the Recycle Bin when available. Linked files are unsupported.

Restore as new instance opens the import dialog. Choose a new name. The existing instance stays intact. If you have removed the original instance, use Add Instance > Import and select the saved ZIP. Only import trusted backups. Files outside the instance, including linked targets, are outside the scope of the backup.

## Releases

The backups branch stores the changes relative to Prism 12.0.0. Every day at 05:17 UTC, or on manual dispatch, Actions checks the most recent stable upstream release. The Windows job applies the launcher and CMake diff to the verified upstream tag, runs an archive round trip, checks the updater configuration, compiles, runs CTest, and packages both Windows variants. A separate job publishes after success. The first three version components identify the upstream tag and the fourth identifies the fork revision. Use the upstream commit in the release notes. Apply the attached Backups.patch to that source to reproduce the modifications.

If a build fails, inspect Actions > PrismBackups stable updates. A conflict requires editing the fork changes before rerunning. The workflow skips already published versions. Builds are unsigned. The checks do not exercise the interactive UI. GitHub may pause scheduled runs on inactive public repositories, so check the Actions page if updates stop.
