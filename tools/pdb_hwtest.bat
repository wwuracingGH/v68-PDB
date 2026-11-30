@echo off
rem PDB bench test console. Double-click it, or run "pdb_hwtest.bat ch 5 on" for one command.
rem Needs Python 3 (python.org) and the Kvaser driver package (kvaser.com).
cd /d "%~dp0"

where py >nul 2>nul || (
    echo Python 3 isn't installed, or the "py" command isn't on PATH.
    echo Install it from python.org, open a new window, and check that "py --version" works.
    pause
    exit /b 1
)

py -c "import can" 2>nul || (
    echo First run: installing python-can...
    py -m pip install --user python-can || (
        echo Installing python-can failed. Is this PC on the internet?
        pause
        exit /b 1
    )
)

py pdb_hwtest.py %*
pause
