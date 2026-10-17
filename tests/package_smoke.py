"""Check the staged package with Qt/development environment paths removed.
This runs on the development host and does not replace clean-VM acceptance.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

package = Path(sys.argv[1]).resolve()
environment = {k: v for k, v in os.environ.items() if not k.upper().startswith(('QT', 'QML'))}
environment['PATH'] = str(Path(os.environ['SystemRoot']) / 'System32')
for name in ['HuffmanTool.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Quick.dll', 'Qt6Qml.dll',
             'Qt6QuickControls2.dll', 'platforms/qwindows.dll', 'qml/QtQuick/Controls/FluentWinUI3/qmldir']:
    assert (package / name).is_file(), f'Missing package dependency: {name}'
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
result = subprocess.run([str(package / 'HuffmanTool.exe'), '--smoke-test'], cwd=package,
                        env=environment, startupinfo=startup, timeout=20, capture_output=True)
assert result.returncode == 0, (result.returncode, result.stderr)
with tempfile.TemporaryDirectory(prefix='BitFold-package-') as folder:
    source = Path(folder) / 'input.txt'
    archive = Path(folder) / 'input.huf'
    restored = Path(folder) / 'restored.txt'
    source.write_bytes(b'BitFold package smoke test\n' * 100)
    for mode, a, b in [('compress', source, archive), ('decompress', archive, restored)]:
        result = subprocess.run([str(package / 'bitfold_cli.exe'), mode, str(a), str(b)],
                                env=environment, startupinfo=startup, timeout=20, capture_output=True)
        assert result.returncode == 0, result.stderr
    assert restored.read_bytes() == source.read_bytes()
print('PASS: packaged native Qt startup and CLI round-trip with development PATH and Qt environment removed.')
