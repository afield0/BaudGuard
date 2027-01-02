"""Generate operator login credentials. Pipe stdout to the server only."""
import json
import os
import secrets
import sys
from pathlib import Path

import pyotp
from argon2 import PasswordHasher

if sys.stdout.isatty():
    sys.exit("Redirect the server configuration to a protected destination.")
os.umask(0o077)
folder = Path.home()/".config"/"baudguard"
folder.mkdir(parents=True, exist_ok=False)
password = secrets.token_urlsafe(24)
otp = pyotp.random_base32()
(folder/"operator.json").write_text(json.dumps({"password":password,"totp":otp},indent=2)+"\n")
print(json.dumps(dict(password_hash=PasswordHasher().hash(password),totp=otp)))
