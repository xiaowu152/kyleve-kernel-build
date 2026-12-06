#!/usr/bin/env python3
import sys, glob, re

ROOT = 'kernel'
NL = chr(92) + 'n'
TAB = chr(9)


def w(p, s):
    open(p, 'w').write(s)


# 1) console: preferred tty0 + initcall_debug forced + ticker + raise loglevel
p = ROOT + '/init/main.c'
s = open(p).read()
decl = 'extern int add_preferred_console(char *name, int idx, char *options);\n\n'
s = s.replace('asmlinkage void __init start_kernel(void)',
              decl + 'asmlinkage void __init start_kernel(void)', 1)
s = s.replace('\tparse_early_param();',
              '\tparse_early_param();\n\tadd_preferred_console("tty", 0, NULL);', 1)
if 'add_preferred_console("tty"' not in s:
    sys.exit('main.c console patch failed')

if 'bool initcall_debug;' not in s:
    sys.exit('initcall_debug decl missing')
s = s.replace('bool initcall_debug;', 'bool initcall_debug = true;', 1)
print('initcall_debug forced')

TICKER = '''

/* ==== kyleve diag ticker ==== */
static struct timer_list diag_timer;

static void diag_tick(unsigned long data)
{
@T@struct task_struct *p = NULL;
@T@struct pid *vpid = find_vpid(1);

@T@if (vpid)
@T@@T@p = pid_task(vpid, PIDTYPE_PID);
@T@if (p)
@T@@T@printk(KERN_EMERG "### TICK up=%lus init=%s state=%ld sig=%05lx tasks=%d@N@",
@T@@T@       (unsigned long)(jiffies / HZ), p->comm, (long)p->state,
@T@@T@       (unsigned long)p->pending.signal.sig[0], nr_threads);
@T@else
@T@@T@printk(KERN_EMERG "### TICK up=%lus init=NONE tasks=%d@N@",
@T@@T@       (unsigned long)(jiffies / HZ), nr_threads);

@T@mod_timer(&diag_timer, jiffies + 5 * HZ);
}

static int __init diag_init(void)
{
@T@init_timer(&diag_timer);
@T@diag_timer.function = diag_tick;
@T@diag_timer.data = 0;
@T@mod_timer(&diag_timer, jiffies + 8 * HZ);
@T@return 0;
}

late_initcall(diag_init);
'''
TICKER = TICKER.replace('@N@', NL).replace('@T@', TAB)
w(p, s + TICKER)
print('main.c ok')

# 2) raise console loglevel so KERN_DEBUG lines reach the screen
p = ROOT + '/kernel/printk.c'
s = open(p).read()
old = '#define DEFAULT_CONSOLE_LOGLEVEL 7'
if old not in s:
    sys.exit('printk.c loglevel define missing')
s = s.replace(old, '#define DEFAULT_CONSOLE_LOGLEVEL 8', 1)
w(p, s)
print('printk.c loglevel -> 8')

# 3) trace pid1 exit
p = ROOT + '/kernel/exit.c'
s = open(p).read()
old = '\tstruct task_struct *tsk = current;\n\tint group_dead;\n'
new = ('\tstruct task_struct *tsk = current;\n\tint group_dead;\n'
       '\tif (tsk->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_EXIT code=%ld comm=%s@N@", code, tsk->comm);\n').replace('@N@', NL)
if old not in s:
    sys.exit('exit.c anchor missing')
w(p, s.replace(old, new, 1))
print('exit.c ok')

# 4) trace signals to pid1
p = ROOT + '/kernel/signal.c'
s = open(p).read()
old = ('static void complete_signal(int sig, struct task_struct *p, int group)\n'
       '{\n\tstruct signal_struct *signal = p->signal;\n\tstruct task_struct *t;\n')
new = (old +
       '\tif (p->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_SIGNAL sig=%d from=%s/%d@N@", sig, current->comm, current->pid);\n').replace('@N@', NL)
if old not in s:
    sys.exit('signal.c anchor missing')
w(p, s.replace(old, new, 1))
print('signal.c ok')

# 5) trace pid1 execve
p = ROOT + '/fs/exec.c'
s = open(p).read()
old = 'static int exec_binprm(struct linux_binprm *bprm)\n{\n'
new = (old +
       '\tif (current->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_EXEC %s@N@", bprm->filename);\n').replace('@N@', NL)
if old in s:
    w(p, s.replace(old, new, 1))
    print('exec.c ok')
else:
    print('exec.c anchor missing, skipped')

# 6) camera extern inline fix
DECL = re.compile(r'extern\s+inline\s+struct\s+camdrv_ss_state\s*\*\s*to_state\(\s*struct\s+v4l2_subdev\s*\*\s*sd\s*\)\s*;')
DEF = ('#include <linux/kernel.h>\n'
       'static inline struct camdrv_ss_state *to_state(struct v4l2_subdev *sd)\n'
       '{\n'
       '\treturn container_of(sd, struct camdrv_ss_state, sd);\n'
       '}\n')
for f in sorted(glob.glob(ROOT + '/drivers/media/video/*.c')):
    s = open(f).read()
    hits = list(DECL.finditer(s))
    if not hits:
        continue
    s = s[:hits[0].start()] + DEF + s[hits[0].end():]
    s = DECL.sub('', s)
    w(f, s)
    print('cam patched', f, len(hits))

print('ALL PATCHES DONE')
