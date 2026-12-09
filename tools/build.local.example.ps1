# Copy to tools\build.local.ps1 (not in git) and set this machine's paths. tools\build.ps1 reads it; a parameter
# given on the command line wins. Leave out a line to use the environment variable already set, if any.
$env:VCPKG_ROOT   = 'C:\path\to\vcpkg'
$env:SKYRIM_DIR   = 'C:\path\to\Skyrim Special Edition'           # -Package: the Papyrus compiler
$env:SPRIGGIT_CLI = 'C:\path\to\SpriggitCLI\Spriggit.CLI.exe'    # -Package: builds ULANA.esp
# $env:ULANA_DIR   = 'C:\path\to\ULANA'                           # default: Documents\ULANA
# $env:ULANA_MINGW = 'C:\path\to\llvm-mingw\bin'                  # the fake ULANA's runtime DLLs, if not on PATH
