#!/usr/bin/env python3
"""dllversion.py <file>: the version in a DLL's properties, with the commit it was built from."""
import re
import sys

data = open(sys.argv[1], 'rb').read()
found = re.search('ProductVersion\0'.encode('utf-16-le') + rb'(?:\0\0)?((?:[^\0]\0)+)', data)
print(found[1].decode('utf-16-le') if found else 'no version')
