"""Inspect paired scale effects, history and repeat profiles."""
import argparse
from collections import defaultdict
import csv
from pathlib import Path
from statistics import median, mean


def inspect(path):
    rows=defaultdict(lambda: defaultdict(list))
    batches=defaultdict(list)
    with path.open(newline='') as f:
        for r in csv.DictReader(f):
            if r['error']:
                print('ERROR',r['tag'],r['mode'],r['error'])
            else:
                rows[r['mode']][r['tag']].append(r)
    with path.with_suffix('.batches.csv').open(newline='') as f:
        for r in csv.DictReader(f):
            batches[(r['mode'],r['trial'],r['source'])].append(r)
    for mode,tags in rows.items():
        print(path.name,mode)
        def value(tag,k='V'):
            return median(int(r[k]) for r in tags[tag])
        pairs=[s for s in tags if s.startswith('A-') and s+'-scaled250' in tags]
        if pairs:
            ratios=[value(s+'-scaled250')/value(s)-1 for s in pairs]
            print('A mean change',f'{mean(ratios):+.3%}','worst',f'{max(ratios):+.3%}',
                  'all trace hashes equal',
                  sum(len({r['sha256'] for r in tags[s]+tags[s+'-scaled250']})==1 for s in pairs),
                  '/',len(pairs))
        for s in ['B-copy-online','B-copy-offline']:
            if s in tags:
                print(s,'second request starts at',value(s,'second_started'),'V',value(s))
        if 'C-history21718' in tags and 'C-only417' in tags:
            print('C suffix nodes',value('C-history21718','remaining'),
                  'last-arrival group V',value('C-history21718','V_last_group'),
                  'isolated',value('C-only417'))
        for (who,trial,source),batch in batches.items():
            if who!=mode:
                continue
            online=batch[:-1]
            first,last=online[:12],online[-12:]
            def show(part):
                vals=[int(r['relative_V']) for r in part]
                micros=[float(r['cpu_us']) for r in part if r['cpu_us']]
                return f'V={median(vals):g}, CPU={median(micros):.2f} us' if micros else f'V={median(vals):g}'
            print('D',source,trial,'first 12',show(first),'last 12',show(last),
                  'all online V range',min(int(r['relative_V']) for r in online),
                  max(int(r['relative_V']) for r in online))
        observed=[(float(r['cpu_s']),s) for s,rs in tags.items() for r in rs if not s.startswith('I-')]
        if observed:
            print('peak CPU (except I)',max(observed))
        print('over one second',[(s,r['cpu_s']) for s,rs in tags.items() for r in rs if int(r['over_1s'])])


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources',nargs='+',type=Path)
    for path in parser.parse_args().sources:
        inspect(path)
