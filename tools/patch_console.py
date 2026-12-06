#!/usr/bin/env python3
# console patch: make tty0 a preferred console + raise default loglevel
import re, sys

p = 'kernel/init/main.c'
s = open(p).read()
d = 'extern int add_preferred_console(char *name, int idx, char *options);\n\n'
s = s.replace('asmlinkage void __init start_kernel(void)',
              d + 'asmlinkage void __init start_kernel(void)', 1)
s = s.replace('\tparse_early_param();',
              '\tparse_early_param();\n\tadd_preferred_console("tty", 0, NULL);', 1)
if 'add_preferred_console("tty"' not in s:
    sys.exit('main.c console patch failed')
open(p, 'w').write(s)
print('main.c patched')

q = 'kernel/kernel/printk.c'
t = open(q).read()
m = re.search(r'#define DEFAULT_CONSOLE_LOGLEVEL \d+', t)
if m:
    t = t[:m.start()] + '#define DEFAULT_CONSOLE_LOGLEVEL 8' + t[m.end():]
    open(q, 'w').write(t)
    print('printk.c loglevel -> 8')
else:
    print('loglevel define not found, skipped')
