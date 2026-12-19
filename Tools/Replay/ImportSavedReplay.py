"""Execute in Unreal Editor to open the latest manually saved Small City replay."""
import runpy
from pathlib import Path

import unreal


if __name__ == '__main__':
    importer = Path(unreal.Paths.project_dir()) / 'Tools' / 'Replay' / 'ImportHighlight.py'
    runpy.run_path(str(importer))['import_highlight'](manual=True)
