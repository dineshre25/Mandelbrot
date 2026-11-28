## Compare MD5

To compare `md5.txt` (generated in the build output directory, e.g. `build/Debug`) against `md5_ref.txt` in PowerShell:

```powershell
diff (gc .\md5.txt) (gc ..\..\md5_ref.txt)
```
