import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'lab'))
from demo import agents, demo, EXE


class LocalLab(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cwd = Path(tmp.name)

    def run_client(self, config, *args):
        path = self.cwd / 'agent.conf'
        path.write_text(config)
        return subprocess.run([EXE, path, '1', '250', '200', *args],
                              env=dict(os.environ, NETWATCH_COMMUNITY='netwatch-lab'),
                              text=True, capture_output=True, timeout=5, cwd=self.cwd)

    def test_transitions(self):
        trace = demo(self.cwd, fast=True).stdout
        self.assertIn('alarms=3 clears=3 unsuccessful_polls=3', trace)
        lines = (self.cwd / 'events.log').read_text().splitlines()
        self.assertEqual([s.split(' ', 1)[1] for s in lines], [
            'poll=3 Switch-B ALARM LINK_NOT_UP',
            'poll=4 Edge-A ALARM INPUT_ERRORS',
            'poll=4 Access-C ALARM NO_RESPONSE',
            'poll=5 Edge-A CLEAR INPUT_ERRORS',
            'poll=6 Switch-B CLEAR LINK_NOT_UP',
            'poll=6 Access-C CLEAR NO_RESPONSE'])
        samples = [s.split() for s in trace.splitlines() if s.startswith('Access-C')]
        self.assertEqual(samples[2][1], 'RETRY')
        self.assertEqual(samples[5][3], '-')
        self.assertGreater(float(samples[6][3]), 0)

    def test_bad_interface(self):
        with agents() as ports:
            self.assertIn('BAD_DATA', self.run_client(f'node {ports[0]} 2').stdout)

    def test_limits(self):
        for config in ['', 'x 0 1', 'x 70000 1', 'x 1111 0', 'x 161 1\nx 162 1']:
            self.assertNotEqual(self.run_client(config).returncode, 0)
        self.assertNotEqual(self.run_client('x 1234 1', '0').returncode, 0)

    def test_independent_snmpget(self):
        with agents() as ports:
            result = subprocess.check_output([
                'snmpget', '-v2c', '-c', 'netwatch-lab', '-Oqv',
                f'127.0.0.1:{ports[0]}', '.1.3.6.1.2.1.31.1.1.1.6.1'],
                env=dict(os.environ, MIBS=''), text=True, timeout=10)
            self.assertGreaterEqual(int(result.strip()), 2**34)


if __name__ == '__main__':
    unittest.main(verbosity=2)
