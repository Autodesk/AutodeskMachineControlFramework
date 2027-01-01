echo off


set STARTTIME=%TIME%
echo Compilation start time: %STARTTIME%

set basepath=%~dp0
echo %basepath%
set builddir=%basepath%build_win64
set outputdir=%builddir%\Output

if not exist "%builddir%" (mkdir "%builddir%")
if not exist "%outputdir%" (mkdir "%outputdir%")
if not exist "%outputdir%\data" (mkdir "%outputdir%\data")
if not exist "%outputdir%\temp" (mkdir "%outputdir%\temp")
if not exist "%builddir%\Artifacts" (mkdir "%builddir%\Artifacts")
if not exist "%builddir%\Deployment" (mkdir "%builddir%\Deployment")
if not exist "%builddir%\DevPackage" (mkdir "%builddir%\DevPackage")
if not exist "%builddir%\DevPackage\Framework" (mkdir "%builddir%\DevPackage\Framework")
if not exist "%builddir%\DevPackage\Framework\HeadersDev" (mkdir "%builddir%\DevPackage\Framework\HeadersDev")
if not exist "%builddir%\DevPackage\Framework\HeadersDev\CppDynamic" (mkdir "%builddir%\DevPackage\Framework\HeadersDev\CppDynamic")
if not exist "%builddir%\DevPackage\Framework\HeadersDriver" (mkdir "%builddir%\DevPackage\Framework\HeadersDriver")
if not exist "%builddir%\DevPackage\Framework\HeadersDriver\CppDynamic" (mkdir "%builddir%\DevPackage\Framework\HeadersDriver\CppDynamic")
if not exist "%builddir%\DevPackage\Framework\InterfacesDev" (mkdir "%builddir%\DevPackage\Framework\InterfacesDev")
if not exist "%builddir%\DevPackage\Framework\PluginCpp" (mkdir "%builddir%\DevPackage\Framework\PluginCpp")
if not exist "%builddir%\DevPackage\Framework\Dist" (mkdir "%builddir%\DevPackage\Framework\Dist")
if not exist "%builddir%\DevPackage\Framework\ClientSource" (mkdir "%builddir%\DevPackage\Framework\ClientSource")
if not exist "%builddir%\Framework" (mkdir "%builddir%\Framework")
if not exist "%builddir%\Framework\HeadersDev" (mkdir "%builddir%\Framework\HeadersDev")
if not exist "%builddir%\Framework\HeadersDev\CppDynamic" (mkdir "%builddir%\Framework\HeadersDev\CppDynamic")
if not exist "%builddir%\Framework\HeadersDriver" (mkdir "%builddir%\Framework\HeadersDriver")
if not exist "%builddir%\Framework\HeadersDriver\CppDynamic" (mkdir "%builddir%\Framework\HeadersDriver\CppDynamic")
if not exist "%builddir%\Framework\InterfacesDev" (mkdir "%builddir%\Framework\InterfacesDev")
if not exist "%builddir%\Framework\PluginCpp" (mkdir "%builddir%\Framework\PluginCpp")
if not exist "%builddir%\Framework\ClientSource" (mkdir "%builddir%\Framework\ClientSource")

copy /y "%basepath%\Framework\PluginCpp\*.*" "%builddir%\Framework\PluginCpp"
if "%ERRORLEVEL%" neq "0" (
	goto ERROR
)

copy /y  "%basepath%\Framework\InterfacesDev\*.*" "%builddir%\Framework\InterfacesDev"
if "%ERRORLEVEL%" neq "0" (
	goto ERROR
)

git rev-parse --verify --short HEAD >"%builddir%\githash.txt"
SET /p GITHASH=<"%builddir%\githash.txt"
echo git hash: %GITHASH%

git rev-parse --verify HEAD >"%builddir%\longgithash.txt"
SET /p LONGGITHASH=<"%builddir%\longgithash.txt"
echo long git hash: %LONGGITHASH%

git log -n 1 --format="%%H" -- "%basepath%Client\core" "%basepath%Client\svelte" >"%builddir%\clientdirhash.txt"
SET /p CLIENTDIRHASH=<"%builddir%\clientdirhash.txt"
echo client dir hash: %CLIENTDIRHASH%

cd /d "%basepath%"

cmake -DAMCF_SOURCE_DIR="%basepath%." -DOUTPUT_FILE="%builddir%\Output\%GITHASH%_core_svelte.client" -DCACHE_DIR="%basepath%build_clientcache" -P "%basepath%BuildScripts\FetchClientPackage.cmake"
if errorlevel 1 goto ERROR

copy /y "%basepath%Artifacts\apidocsdist\apidocspackage.zip" "%builddir%\Output\%GITHASH%_core.apidocs"
if "%ERRORLEVEL%" neq "0" (
	goto ERROR
)

cd "%builddir%"

echo "Building Core Modules"
call cmake -DINCLUDE_SDK_TESTS=ON ..
if errorlevel 1 goto ERROR

REM call cmake -G "MinGW Makefiles" ..
cmake --build . --config Release -- /m
if errorlevel 1 goto ERROR


echo "Building Package XML"

"%builddir%\DevPackage\Framework\create_package_xml.exe" --config "%builddir%\Output\%GITHASH%_config.xml" --devpackage %GITHASH% --output "%builddir%\Output\%GITHASH%_package.xml" --serveroutput "%builddir%\Output\amc_server.xml"

echo "Building Deployment ZIP"
"%builddir%\DevPackage\Framework\create_deployment_zip.exe" --package "%builddir%\Output\%GITHASH%_package.xml" --output "%builddir%\Deployment\AMCF_Deploy_%GITHASH%.zip"

echo "Building Developer Package"
cd "%builddir%\DevPackage"

copy ..\githash.txt Framework\Dist\disthash.txt
copy ..\Output\amc_win32.exe Framework\Dist\
copy ..\Output\amc_server.exe Framework\Dist\
copy ..\Output\%GITHASH%_core_libmc.dll Framework\Dist\
copy ..\Output\%GITHASH%_core_lib3mf.dll Framework\Dist\
copy ..\Output\%GITHASH%_core_libmcdata.dll Framework\Dist\
if exist ..\Output\%GITHASH%_core_svelte.client (
	copy ..\Output\%GITHASH%_core_svelte.client Framework\Dist\
)
copy ..\Output\%GITHASH%_core.apidocs Framework\Dist\
copy ..\Output\%GITHASH%_*.data Framework\Dist\
copy ..\Output\%GITHASH%_driver_*.dll Framework\Dist\
copy ..\..\Framework\HeadersDev\CppDynamic\*.* Framework\HeadersDev\CppDynamic
copy ..\..\Framework\InterfacesDev\*.* Framework\InterfacesDev
copy ..\..\Framework\PluginCpp\*.* Framework\PluginCpp
del Framework\Dist\%GITHASH%_core.data

cd %builddir%
"%builddir%\DevPackage\Framework\create_dev_package.exe" .\DevPackage\Framework .\DevPackage\ %LONGGITHASH% win64

copy "%builddir%\DevPackage\amcf_win64_%LONGGITHASH%.zip" "%builddir%\Artifacts\devpackage_win64.zip" /Y

echo "Build done!"

IF "%UPLOADTOPACKAGEREPOSITORY%"=="true" (
    echo "Uploading to package repository: %AMCF_PACKAGE_REPOSITORY%"
    echo "Using key file: %AMCF_PACKAGE_REPOSITORY_KEYFILE%"
	cd "%basepath%"
    "%basepath%\DevTools\pscp.exe" -hostkey %AMCF_HOSTKEY% -batch -i "%AMCF_PACKAGE_REPOSITORY_KEYFILE%" -v "%builddir%\DevPackage\amcf_win64_%LONGGITHASH%.zip" %AMCF_PACKAGE_REPOSITORY%
)

goto END

:ERROR
echo "------------------------------------------------------------"
echo "FATAL BUILD ERROR!"
echo "------------------------------------------------------------"

:END

echo Compilation start time: %STARTTIME%
set ENDTIME=%TIME%
echo Compilation end time: %ENDTIME%


if "%1" neq "NOPAUSE" (
	pause
)


exit 0
