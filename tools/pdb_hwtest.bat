@echo off
rem PDB bench test console. Double-click it, or run "pdb_hwtest.bat ch 5 on" for one command.
rem Needs Python 3 (python.org, with the py launcher) and the Kvaser driver package.
cd /d "%~dp0"
py -c "import can" 2>nul || py -m pip install --user python-can
py pdb_hwtest.py %*
pause
