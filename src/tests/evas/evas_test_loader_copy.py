import os
from pathlib import Path
import subprocess
import sys
import tempfile


copy_script = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(prefix='evas loader ') as directory:
    root = Path(directory)
    for suffix in ('', '.exe'):
        src = root / ('evas_image_loader.rsvg' + suffix)
        aliases = [root / 'evas_image_loader.svg', root / 'evas_image_loader.svg.gz']
        src.write_bytes(b'original loader')
        src.chmod(0o755)

        for contents in (b'original loader', b'rebuilt loader'):
            src.write_bytes(contents)
            subprocess.run([sys.executable, str(copy_script), str(src),
                            *map(str, aliases)], check=True)
            for dst in aliases:
                assert dst.read_bytes() == contents
                assert os.access(dst, os.X_OK)
            assert src.read_bytes() == contents

        # Upgrading an existing Unix build must not copy a loader onto itself.
        if os.name != 'nt':
            for dst in aliases:
                dst.unlink()
                dst.symlink_to(src.name)
            subprocess.run([sys.executable, str(copy_script), str(src),
                            *map(str, aliases)], check=True)
            for dst in aliases:
                assert dst.read_bytes() == contents
                assert os.access(dst, os.X_OK)
            assert src.read_bytes() == contents

        for dst in aliases:
            dst.unlink()
