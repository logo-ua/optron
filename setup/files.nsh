; What the installer copies. A new file needs two lines here: one to copy it and one to delete it
!macro PUT_FILES
  SetOutPath "$INSTDIR"
  !insertmacro PUT "Optron.exe" "..\out\Optron.exe" 15
  !insertmacro PUT "optron-media.dll" "..\out\optron-media.dll" 50
  !insertmacro PUT "optron-vector.dll" "..\out\optron-vector.dll" 55
  !insertmacro PUT "pdfium.dll" "..\out\pdfium.dll" 63
  !insertmacro PUT "gsdll64.dll" "..\out\gsdll64.dll" 74
  !insertmacro PUT "LICENSES.txt" "LICENSES.txt" 74
!macroend
!macro DROP_FILES
  !insertmacro DROP "$INSTDIR\Optron.exe"
  !insertmacro DROP "$INSTDIR\optron-media.dll"
  !insertmacro DROP "$INSTDIR\optron-vector.dll"
  !insertmacro DROP "$INSTDIR\pdfium.dll"
  !insertmacro DROP "$INSTDIR\gsdll64.dll"
  !insertmacro DROP "$INSTDIR\LICENSES.txt"
!macroend
