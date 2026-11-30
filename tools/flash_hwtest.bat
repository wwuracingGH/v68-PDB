@echo off
rem Flashes the PDB bench test firmware through an ST-Link. Double-click it.
rem Needs STM32CubeProgrammer (or STM32CubeIDE) installed, the ST-Link plugged in, and the board powered.
rem Another file: flash_hwtest.bat path\to\firmware.hex  (a relative path starts from this tools folder)
setlocal
cd /d "%~dp0"

set "HEX=%~1"
if "%HEX%"=="" set "HEX=firmware\v68pdb_hwtest.hex"
if not exist "%HEX%" (
    echo Can't find %HEX%.
    echo Get the whole repo on branch PDB_MVP: the firmware file is in tools\firmware.
    pause
    exit /b 1
)

rem STM32_Programmer_CLI: on PATH, else STM32CubeProgrammer's default folder, else inside STM32CubeIDE
set "CLI="
for %%P in (STM32_Programmer_CLI.exe) do set "CLI=%%~$PATH:P"
if not defined CLI if exist "%ProgramFiles%\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe" set "CLI=%ProgramFiles%\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe"
if not defined CLI for /d %%D in ("C:\ST\STM32CubeIDE*") do for /d %%E in ("%%~D\STM32CubeIDE\plugins\*cubeprogrammer*") do if exist "%%~E\tools\bin\STM32_Programmer_CLI.exe" set "CLI=%%~E\tools\bin\STM32_Programmer_CLI.exe"
if not defined CLI (
    echo STM32CubeProgrammer isn't installed.
    echo Install it from st.com, search for STM32CubeProgrammer, and let it install the ST-LINK driver.
    echo Then run this again.
    pause
    exit /b 1
)

echo Flashing %HEX%
echo.
"%CLI%" -c port=SWD -w "%HEX%" -v -rst
if errorlevel 1 (
    echo.
    echo Flashing failed. Check that the board is powered, the ST-Link is plugged into USB and into
    echo the board's SWD header, and that the STM32CubeProgrammer window isn't open and connected.
    pause
    exit /b 1
)
echo.
echo Done. The board has restarted: watch the LED.
pause
