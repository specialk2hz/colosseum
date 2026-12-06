#!/usr/bin/env python3
"""igbrainstat.py -- what bots spend their time on, from the brain status lines (IG-55).

Reads the `igbrain <client> <seconds> <line>` lines a server logs with ig_chasebrain 2 (an igbench run's
logs/*.log, or a live console log) and reports, per standing task (get flag, defend, carry flag, ...):

  - the share of the task's time spent on each kind of errand (re-arm, top-up, railgun trip, fight, chase,
    retreat, nearby item, item in a fight, roamer's item) and on the task itself (none);
  - errands started per bot per minute;
  - the median errand length;
  - how many errands end with the task changed (and how many end in death).

A line holds until the bot's next one (bots resend every 5 s regardless, a change at most every 0.2 s, so
errands shorter than 0.2 s are missed). An errand is a run of lines with the same kind of doing; a change of
item inside a re-arm is the same errand. Time while dead is left out.

  python3 tools/igbrainstat.py work/ctfbench/st1/logs/*.log [--window 600]

With the libvar ig_armgoallog 1 the brain also logs each arm item it picks (`igarmgoal <client> team <t> <kind>
item <n> <name>`); --races then counts races: a bot picking the item a teammate is already on its way to.
"""
import argparse
import collections
import re
import statistics
import sys

LINE = re.compile(r'^igbrain (\d+) ([\d.]+) (.*)$')
ROLE = re.compile(r'^(Defense|Midfield|Offense)( \((help|runner)\))?: ')   # the role in front (2026-12-06): not part of the task
KINDS = ['none', 're-arm', 'top-up', 'railgun trip', 'fight', 'chase', 'retreat', 'nearby', 'fight item', 'item']


def kind_of(doing):
    if not doing:
        return 'none'
    if doing.startswith('fight, item'):
        return 'fight item'
    for k in ('re-arm', 'top-up', 'railgun trip', 'fight', 'chase', 'retreat', 'nearby', 'item'):
        if doing.startswith(k):
            return k
    return 'other'


def parse(path, window):
    rows = []
    with open(path, errors='replace') as f:
        for ln in f:
            m = LINE.match(ln.rstrip('\n'))
            if m:
                rows.append((int(m.group(1)), float(m.group(2)), ROLE.sub('', m.group(3))))
    if not rows:
        return [], 0, 0
    tend = max(r[1] for r in rows)
    tstart = tend - window if window else min(r[1] for r in rows)
    per = collections.defaultdict(list)
    for c, t, line in rows:
        head = line.split(' | ')[0]
        if line.strip() == 'dead':
            per[c].append((t, None, None))
            continue
        task, _, doing = head.partition(' > ')
        per[c].append((t, task.strip(), kind_of(doing.strip())))
    return per, tstart, tend


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('logs', nargs='+')
    ap.add_argument('--window', type=float, default=600, help='seconds at the end of each log (0: all)')
    ap.add_argument('--races', action='store_true', help='teammates going for the same arm item')
    a = ap.parse_args()
    if a.races:
        return races(a.logs, a.window)

    tasktime = collections.defaultdict(lambda: collections.Counter())    # task -> kind -> seconds
    errands = collections.defaultdict(list)    # task at start -> [(kind, length, end)]
    botmin = 0.0
    for path in a.logs:
        per, t0, t1 = parse(path, a.window)
        for c, seq in per.items():
            seq.append((t1, 'END', 'END'))
            if any(s[0] >= t0 for s in seq):
                botmin += (t1 - max(t0, seq[0][0])) / 60
            cur = None    # (task at start, kind, start time)
            for (t, task, kind), (tn, _, _) in zip(seq, seq[1:]):
                a0, a1 = max(t, t0), min(tn, t1)
                if task and a1 > a0:
                    tasktime[task][kind] += a1 - a0
                # errand bookkeeping (only errands that start inside the window count)
                if cur and kind != cur[1]:
                    end = 'death' if task is None else ('task changed' if task != cur[0] else 'done')
                    if cur[2] >= t0:
                        errands[cur[0]].append((cur[1], t - cur[2], end))
                    cur = None
                if not cur and task and kind != 'none':
                    cur = (task, kind, t)
            # an errand still open at the end is not counted

    tasks = sorted(tasktime, key=lambda k: -sum(tasktime[k].values()))
    used = [k for k in KINDS + ['other'] if any(tasktime[t][k] for t in tasks)]
    print(f'{len(a.logs)} logs, {botmin:.0f} bot-minutes\n')
    print('## Time on each task, by what the bot is doing (% of the task\'s time)\n')
    print('| task | min/bot | ' + ' | '.join(used) + ' |')
    print('|---|---|' + '---|' * len(used))
    for t in tasks:
        tot = sum(tasktime[t].values())
        print(f'| {t} | {tot / 60 / botmin * 10:.2f} per 10 | ' +
              ' | '.join(f'{100 * tasktime[t][k] / tot:.0f}' for k in used) + ' |')
    print('\n## Errands, by the task they interrupt\n')
    print('| task | errands/bot/min | median s | task changed | death | done |')
    print('|---|---|---|---|---|---|')
    for t in tasks:
        e = errands[t]
        if not e:
            continue
        n = len(e)
        ends = collections.Counter(x[2] for x in e)
        print(f'| {t} | {n / botmin:.2f} | {statistics.median(x[1] for x in e):.1f} | '
              f'{100 * ends["task changed"] / n:.0f}% | {100 * ends["death"] / n:.0f}% | {100 * ends["done"] / n:.0f}% |')
    print('\n## Errands, by kind (all tasks)\n')
    print('| kind | errands/bot/min | median s | task changed | death | done |')
    print('|---|---|---|---|---|---|')
    allk = collections.defaultdict(list)
    for t in errands:
        for x in errands[t]:
            allk[x[0]].append(x)
    for k in KINDS + ['other']:
        e = allk.get(k)
        if not e:
            continue
        n = len(e)
        ends = collections.Counter(x[2] for x in e)
        print(f'| {k} | {n / botmin:.2f} | {statistics.median(x[1] for x in e):.1f} | '
              f'{100 * ends["task changed"] / n:.0f}% | {100 * ends["death"] / n:.0f}% | {100 * ends["done"] / n:.0f}% |')
    # task changes during arm-ups, by what they changed to
    ch = collections.Counter()
    for path in a.logs:
        per, t0, t1 = parse(path, a.window)
        for c, seq in per.items():
            for (t, task, kind), (tn, task2, kind2) in zip(seq, seq[1:]):
                if t >= t0 and task and task2 and task != task2 and kind in ('re-arm', 'top-up', 'railgun trip'):
                    ch[(task, task2)] += 1
    if ch:
        print('\n## Task changes while arming up (from -> to: count)\n')
        for (f, to), n in ch.most_common(12):
            print(f'- {f} -> {to}: {n}')


def races(paths, window):
    """A race: a bot picks an arm item a teammate picked and is still on (its status still an arm-up)."""
    goal = re.compile(r'^igarmgoal (\d+) team (\d+) (\w+) item (\d+) (.*)$')
    picks = nraces = 0
    botmin = 0.0
    byitem = collections.Counter()
    kinds = collections.Counter()
    for path in paths:
        rows = []
        t = 0.0
        with open(path, errors='replace') as f:
            for ln in f:
                ln = ln.rstrip('\n')
                m = LINE.match(ln)
                if m:
                    t = float(m.group(2))
                    rows.append(('s', t, int(m.group(1)), ROLE.sub('', m.group(3))))
                    continue
                m = goal.match(ln)
                if m:
                    rows.append(('g', t, int(m.group(1)), (int(m.group(2)), m.group(3), int(m.group(4)), m.group(5))))
        if not rows:
            continue
        tend = max(r[1] for r in rows)
        t0 = tend - window if window else 0
        clients = {r[2] for r in rows if r[0] == 's'}
        botmin += len(clients) * (tend - t0) / 60
        on = {}    # client -> (team, item) while its status is an arm-up
        for kind, tm, c, x in rows:
            if kind == 's':
                head = x.split(' | ')[0]
                doing = head.partition(' > ')[2]
                if not doing.startswith(('re-arm', 'top-up', 'railgun trip')):
                    on.pop(c, None)
                continue
            team, k, item, name = x
            if tm >= t0:
                picks += 1
                if any(oc != c and ot == team and oi == item for oc, (ot, oi) in on.items()):
                    nraces += 1
                    byitem[name] += 1
                    kinds[k] += 1
            on[c] = (team, item)
    print(f'{len(paths)} logs, {botmin:.0f} bot-minutes: {picks} arm item picks, {nraces} races '
          f'({100 * nraces / max(picks, 1):.0f}% of picks, {nraces / max(botmin, 1):.2f} per bot per minute)')
    print('raced items:', ', '.join(f'{k} {v}' for k, v in byitem.most_common(10)))
    print('by kind of pick:', ', '.join(f'{k} {v}' for k, v in kinds.most_common()))


if __name__ == '__main__':
    sys.exit(main())
