# Field Library 1.1

An offline touch catalogue and text reader for CroS. Requires the browser-capable CSP runtime introduced in development revision V5.9.62.

## Installation

Copy `ExtDisk/Packages/Field_Library_1_1.csp` to the SD card's `/Packages/` folder. Install the CSP with File Manager. If upgrading, back up the existing data, uninstall the previous package and install this version without replacing your imported references.

## Local reference material

No reference articles, manuals or illustrations are distributed here. The optional [preparation tool](../../Tools/prepare_field_library.py) converts locally supplied text files from collections laid out like [esp32-cyd-survival-wiki](https://github.com/everyday3d/esp32-cyd-survival-wiki). Obtain material you are entitled to use; consult the original publisher and retain all applicable licences and notices.

From the repository root, with Python 3:

```bash
python3 Tools/prepare_field_library.py "/path/to/extracted/collection" --output "./prepared-library"
```

Merge the generated CroS folder with the SD card root **only after backing up existing Field Library data**. The catalogue and article pages are stored under `/CroS/AppData/field-library/`. The app supports categories, search, paged reading and saved favourites. The converter does not fetch content or supply medical/survival guidance of its own. Refer to authoritative sources for safety-critical information.

The original public-release book icon is included under ExtDisk/CroS/AppData/field-library/icon.csi. Merge just this file into your existing data folder.
