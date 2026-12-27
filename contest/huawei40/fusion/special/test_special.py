"""Independent checker self-tests. Run from the directory with special.py."""
import io
import unittest
from special import Instance, cases, replay


def read(c, lines):
    return replay(c, io.StringIO('\n'.join(lines)+'\n'))[0]


class Special(unittest.TestCase):
    def setUp(self):
        self.online,self.offline=cases('B')
        self.ok=['1','1 1 1 1','4','1 2 2 1','1 3 2 2','2 1 3 1','2 2 4 1']
        self.late=self.ok[:-2]+['2 1 101 1','2 2 102 1']

    def test_release(self):
        for c,stable,delayed in [(self.offline,307,503),(self.online,310,506)]:
            def schedule(early):
                plan = self.ok if early else self.late
                if c == self.offline:
                    return plan
                initial = self.ok[:2]+['2']+self.ok[3:5]
                if early:
                    return initial+['1',self.ok[-2],'1',self.ok[-1]]+['0']*96+[
                        '2','3 1 101 2','3 2 103 2']
                return initial+['0']*98+['4',*self.late[-2:],'3 1 101 2','3 2 103 2']
            self.assertEqual(read(c,schedule(True))['V'],stable)
            self.assertEqual(read(c,schedule(False))['V'],delayed)

    def test_rejected(self):
        for why,lines in {
            'source buffer active through copy step':self.ok[:-2]+['2 1 2 1','2 2 4 1'],
            'unseen request': ['2','1 1 1 1','2 1 3 1','3','1 2 2 1','1 3 2 2','2 2 4 1'],
            'starts too early':self.ok[:-2]+['2 1 1 1','2 2 4 1'],
            'missing launch':self.ok[:2]+['3']+self.ok[3:-1],
            'mutates the committed prefix':self.ok[:-1]+['1 1 5 1'],
            'dependency':self.ok[:-1]+['2 2 3 1'],
            'beyond time bound':self.ok[:-1]+['2 2 5000 1']
        }.items():
            with self.subTest(why=why), self.assertRaises(AssertionError):
                read(self.offline,lines)
        one=Instance('single',[100,60],1,self.offline.jobs)
        with self.assertRaises(AssertionError):
            read(one,self.ok)

    def test_scale(self):
        it=cases('A')
        for a,b in zip(it,it):
            self.assertEqual(a.slots,b.slots)
            self.assertEqual([x*250 for x in a.caps],b.caps)
            self.assertEqual([(t,d,[(u,v,250*z) for u,v,z in e]) for t,d,e in a.jobs], b.jobs)

    def test_history(self):
        first,second=cases('C')
        self.assertEqual(first.nodes,21718)
        self.assertEqual(second.nodes,417)
        self.assertEqual(first.caps,second.caps)
        self.assertEqual([(0,d,e) for t,d,e in first.jobs if t==first.last],second.jobs)

    def test_bounds(self):
        count=0
        for group in 'ABCDEFXI':
            for c in cases(group):
                c.batches()
                count+=1
                if group=='F':
                    self.assertEqual(c.nodes,int(c.tag.split('-')[1]))
        self.assertEqual(count,34)


if __name__ == '__main__':
    unittest.main()
