# Starts the web platform tests' own server (wptserve and its WebSocket server) without the packages
# their `wpt serve` installs first.
#   WPT=<root of the tests> python3 serve.py --config <file>
import os
import sys

root = os.environ['WPT']
sys.path.insert(0, root)
os.chdir(root)
from tools import localpaths  # noqa: E402,F401  (it adds what the server imports to the path)

if __name__ == '__main__':  # its processes load this file again
    from tools.serve import serve
    serve.main()
