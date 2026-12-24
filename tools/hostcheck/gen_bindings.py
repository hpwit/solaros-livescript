#!/usr/bin/env python3
"""Writes bindings.inc: the names adapter/*.cpp give the scripts
(bindFunction(), bindVariable(), the F() of settings.cpp, the resolutions'
names), with stand-in functions and variables: only their names and types
matter to a compile."""
import glob, os, re
here = os.path.dirname(os.path.abspath(__file__))
adapter = os.path.join(here, "..", "..", "adapter")
TEXT = r'(?:\(char \*\))?\s*("[^"]*")'
out = []
for path in sorted(glob.glob(os.path.join(adapter, "*.cpp"))):
    src = open(path).read()
    for m in re.finditer(r'\b(?:bindFunction|F)\(\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*,\s*(?:(NULL)|' + TEXT + r')\s*,', src):
        kind, name, null, args = m.groups()
        out.append('bindFunction((char *)%s, (char *)%s, %s, (void *)stand_in);'
                   % (kind, name, 'NULL' if null else '(char *)' + args))
    for m in re.finditer(r'\bbindVariable\(\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*,', src):
        out.append('bindVariable((char *)%s, (char *)%s, NULL, (void *)stand_in_data);' % m.groups())
    names = re.search(r"resolutionNames\[\] = \{([^}]*)\}", src)
    if names:
        for n in re.findall(r'"\w+"', names.group(1)):
            out.append('bindVariable((char *)"int", (char *)%s, NULL, (void *)stand_in_data);' % n)
open(os.path.join(here, "bindings.inc"), "w").write("\n".join(out) + "\n")
print(len(out), "names")
