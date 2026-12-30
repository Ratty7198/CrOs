# CroS CSP developer guide (draft)

A CSP package is a text application distributed as a `.csp` file, installed on EXT Disk. CSP/2 uses a restricted Lua 5.4 runtime with native LVGL controls; it is not a general-purpose Lua environment. Apps are not given arbitrary access to hardware, files, processes or the network.

Example metadata:

```text
CSP/2
id=example
name=Example
version=1.0
runtime=lua
---
```

The Lua script follows the separator. Use the packaged To Do and Field Library examples as working references. Maximum package size in the development runtime is 16 KiB.

## Data permissions

Optional `assets=read` restricts readable text assets to a package's own `/CroS/AppData/<id>/` directory. With `state=local` as well, `cros.state_save(text)` saves its private `state.txt` (maximum 4096 bytes). For the V5.9.85 development runtime, `cros.state_save(text, slot)` writes `list-N.txt`, for integer slots 1–8 (maximum 8192 bytes each). The data directory must already exist. There is one state write per callback; the write is staged before replacing the old state.

Do not reset another app's data or ship blank state as an upgrade. All assets and saves are subject to the runtime's text validation, memory, I/O and execution limits.

## User interface

Use `cros.input`, `cros.text`, `cros.status`, `cros.button`, and `cros.document` for bounded forms and documents. Existing button labels may be changed with `cros.button_title(index, text)`.

For touch catalogue APIs, see [CSP-Browser-API.txt](CSP-Browser-API.txt).

The V5.9.85 checklist is created with `cros.checklist(callback)` after exactly two input fields. Its callback gets a one-based event (1 select, 2 toggle, 3 previous, 4 next) and one-based visible row. `cros.checklist_items(titles, details, checked, selected, previous, next, range, checkable, priorities)` supplies up to four visible titles/details, Boolean checked states and optional priorities, selected row (0 for none), page availability, a range label and whether the independent toggles are shown.

To Do 1.1 demonstrates a complete checklist with separate SD files. Field Library 1.1 demonstrates the browser API and optional local state. More SDK detail and tests will accompany the verified firmware release.
