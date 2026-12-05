#!/usr/bin/env python3
import sys

ROOT = 'kernel'


def w(p, s):
    open(p, 'w').write(s)


# 1) force preferred console tty0 and add status ticker
p = ROOT + '/init/main.c'
s = open(p).read()
decl = 'extern int add_preferred_console(char *name, int idx, char *options);\n\n'
s = s.replace('asmlinkage void __init start_kernel(void)',
              decl + 'asmlinkage void __init start_kernel(void)', 1)
s = s.replace('\tparse_early_param();',
              '\tparse_early_param();\n\tadd_preferred_console("tty", 0, NULL);', 1)
if 'add_preferred_console("tty"' not in s:
    sys.exit('main.c console patch failed')

TICKER = '''

/* ==== kyleve diag ticker ==== */
static struct timer_list diag_timer;

static void diag_tick(unsigned long data)
{
	struct task_struct *p = NULL;
	struct pid *vpid = find_vpid(1);

	if (vpid)
		p = pid_task(vpid, PIDTYPE_PID);
	if (p)
		printk(KERN_EMERG "### TICK up=%lus init=%s state=%ld sig=%05lx vm=%luMB tasks=%d\n",
		       (unsigned long)(jiffies / HZ), p->comm, (long)p->state,
		       (unsigned long)p->pending.signal.sig[0],
		       (unsigned long)(p->total_vm >> 8), nr_threads);
	else
		printk(KERN_EMERG "### TICK up=%lus init=NONE tasks=%d\n",
		       (unsigned long)(jiffies / HZ), nr_threads);

	mod_timer(&diag_timer, jiffies + 5 * HZ);
}

static int __init diag_init(void)
{
	init_timer(&diag_timer);
	diag_timer.function = diag_tick;
	diag_timer.data = 0;
	mod_timer(&diag_timer, jiffies + 8 * HZ);
	return 0;
}

late_initcall(diag_init);
'''
s = s + TICKER
w(p, s)
print('main.c ok')

# 2) trace pid1 exit
p = ROOT + '/kernel/exit.c'
s = open(p).read()
old = '\tstruct task_struct *tsk = current;\n\tint group_dead;\n'
new = ('\tstruct task_struct *tsk = current;\n\tint group_dead;\n'
       '\tif (tsk->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_EXIT code=%ld comm=%s\\n", code, tsk->comm);\n')
if old not in s:
    sys.exit('exit.c anchor missing')
w(p, s.replace(old, new, 1))
print('exit.c ok')

# 3) trace signals to pid1
p = ROOT + '/kernel/signal.c'
s = open(p).read()
old = ('static void complete_signal(int sig, struct task_struct *p, int group)\n'
       '{\n\tstruct signal_struct *signal = p->signal;\n\tstruct task_struct *t;\n')
new = (old +
       '\tif (p->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_SIGNAL sig=%d from=%s/%d\\n", sig, current->comm, current->pid);\n')
if old not in s:
    sys.exit('signal.c anchor missing')
w(p, s.replace(old, new, 1))
print('signal.c ok')

# 4) trace pid1 execve
p = ROOT + '/fs/exec.c'
s = open(p).read()
old = 'static int exec_binprm(struct linux_binprm *bprm)\n{\n'
new = (old +
       '\tif (current->pid == 1)\n'
       '\t\tprintk(KERN_EMERG "### INIT_EXEC %s\\n", bprm->filename);\n')
if old in s:
    w(p, s.replace(old, new, 1))
    print('exec.c ok')
else:
    print('exec.c anchor missing, skipped')

# 5) camera extern inline fix
import glob, re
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
