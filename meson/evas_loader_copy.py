import os
import shutil
import sys


for dst in sys.argv[2:]:
    # Older build trees contain symlinks pointing back to the input.
    if os.path.islink(dst):
        os.unlink(dst)
    shutil.copy2(sys.argv[1], dst)
