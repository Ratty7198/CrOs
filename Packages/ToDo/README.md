# To Do 1.1

Requires CroS development revision V5.9.85 or a compatible public release.

## Fresh installation

Copy the contents of `ExtDisk/` to the root of the FAT32 SD card, merging folders. Open `/Packages/To_Do.csp` in CroS File Manager and select Install.

**Do not copy the starter files over existing data.** For an upgrade, close To Do, back up `/CroS/AppData/todo/`, uninstall the previous package in Package Manager and copy only `To_Do.csp` before reinstalling.

## Use

- Tap a circle to independently mark a task done or reopen it.
- Tap a row to edit its task title and note, then Save.
- Add creates a task using the input fields.
- Priority toggles its priority marker, and Delete requires confirmation.
- Lists opens the list picker. Tap a list name to open it directly.
- Type a new list name and tap New List; Rename and Delete Empty use the list management controls.
- Filter cycles All/Open/Done, and Previous/Next page through the rows.

Eight named lists, up to 32 tasks per list, up to 96 UTF-8 bytes each for titles and notes. Every list is stored in its own file on the SD card, with `state.txt` holding list names. Old version-1 list files remain readable; saving a list upgrades it to the version-2 notes format. If rolling back to To Do 1.0, use your old-format backup.

The checked-in starter files are empty and contain no private data. The starter directory includes the original public-release To Do icon. On an upgrade, copy the new CSP and optional icon only; retain all existing list files.
