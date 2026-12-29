"""Verify the impact of neighborhood reordering with one committed prefix."""
import csv
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from native import prepare,CONTEST
from workloads import dataset, encode


def experiment(src, out):
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        code = Path(src).read_text()
        anchor = '        if (FUSION_LEVEL >= 5 && units < 9000 && allowed(refine)) {'
        assert code.count(anchor)==1
        instrument = code.replace(anchor, '        Cost initial = optimum; Cost prior = optimum; int checked = 0;\n'+anchor)
        move = '            neighborhoods(startTime + .885 * budget, units);'
        assert instrument.count(move)==1
        instrument = instrument.replace(move, '            prior = optimum; checked = 1;\n'+move)
        instrument = instrument.replace('        tighten(fixed, cap);',
           r'''        const Cost after = optimum;
        tighten(fixed, cap);
        std::fprintf(stderr,"initial=%lld before=%lld after=%lld final=%lld checked=%d\\n",
                     (long long)initial,(long long)prior,(long long)after,(long long)optimum,checked);''')
        candidate = tmp/'candidate.cpp'
        candidate.write_text(instrument)
        programs=prepare("trace",candidate)
        wanted={r['tag'] for name in ('level0.csv','level0-old.csv') for r in csv.DictReader(open(name))}
        n=0
        with open(out,'x',newline='') as file:
            for suite,_,tag,_,c in dataset(tmp,'all'):
                if tag not in wanted:
                    continue
                target=tmp/'case.in'
                target.write_text(encode(c))
                saved=tmp/'out'
                run=subprocess.run([sys.executable,'-B',CONTEST/'run.py','--measure','--save',saved,
                               programs['judge'][0],target,programs['trace'][0]], check=True, capture_output=True,text=True)
                row={k:int(v) for k,v in re.findall(r'(initial|before|after|final|checked)=(\d+)',run.stderr)}
                actual=c.check(saved.read_text())['V']
                saved.unlink()
                assert run.stdout.startswith('VALID ') and row['final']==actual
                assert row['initial']>=row['before']>=row['after']>=row['final']
                if n==0:
                    writer=csv.DictWriter(file,fieldnames=['tag',*row])
                    writer.writeheader()
                writer.writerow(dict(tag=tag,**row))
                n+=1
        assert n==38
        print(n,'checked')


if __name__=='__main__':
    experiment(sys.argv[1], sys.argv[2])
