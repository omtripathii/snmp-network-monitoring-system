"""Run the same isolated scenario for the CLI demo and integration tests."""
from contextlib import contextmanager
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / 'build/netwatch'


@contextmanager
def agents():
    p = subprocess.Popen([sys.executable, ROOT / 'lab/agents.py', '--auto'],
                         stdout=subprocess.PIPE, text=True)
    try:
        response = p.stdout.readline().split()
        if len(response) != 4 or response[0] != 'READY':
            raise RuntimeError('Could not start agents')
        yield response[1:]
    finally:
        p.terminate()
        p.wait(timeout=5)
        p.stdout.close()


def demo(directory, fast=False):
    with agents() as ports, tempfile.TemporaryDirectory() as temp:
        config = Path(temp) / 'nodes.conf'
        labels = ['Edge-A', 'Switch-B', 'Access-C']
        config.write_text(''.join(f'{label} {port} 1\n' for label, port in zip(labels, ports)))
        args = [EXE, config, '8', '200' if fast else '800', '120' if fast else '250']
        return subprocess.run(args, cwd=directory, check=True, timeout=20, text=True,
                              env=dict(os.environ, NETWATCH_COMMUNITY='netwatch-lab'),
                              capture_output=fast)


if __name__ == '__main__':
    directory = ROOT / 'logs'
    directory.mkdir(exist_ok=True)
    demo(directory)
    print('Event history saved to logs/events.log')
