# Numbers to text and back, and the store of small pieces of memory, with random values.
Set-Location "$PSScriptRoot\..\.."
gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable -fsanitize=undefined -fsanitize-trap=undefined -o build\numbers.exe tests\numbers\test.c
if ($LASTEXITCODE) { 'FAIL numbers: build'; exit 1 }
.\build\numbers.exe
exit $LASTEXITCODE
