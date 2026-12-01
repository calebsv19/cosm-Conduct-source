import subprocess,tempfile,sys
with tempfile.TemporaryDirectory(prefix='session-proof-',dir=sys.argv[2]) as root:subprocess.run([sys.argv[1],root],check=True)
