## Compare MD5

To compare `md5.txt` (generated in `build/Release` or `build/Debug`) against `md5_ref.txt` in PowerShell:

### Full comparison
From `build/Release` (or `build/Debug`):
```powershell
diff (gc .\md5.txt) (gc ..\..\md5_ref.txt)
```

### Compare only overlapping lines (minimum length of both files)
From `build/Release` (or `build/Debug`):
```powershell
$a = gc .\md5.txt; $b = gc ..\..\md5_ref.txt; $n = [Math]::Min($a.Count, $b.Count); diff ($a | select -First $n) ($b | select -First $n)
```

From the project root (`c:\Projects\Mandelbrot`):
```powershell
$a = gc .\build\Release\md5.txt; $b = gc .\md5_ref.txt; $n = [Math]::Min($a.Count, $b.Count); diff ($a | select -First $n) ($b | select -First $n)
```

*(If nothing is printed, all `$n` overlapping frames match.)*

## Trace Analyzer Setup (`.venv`)

To recreate the Python virtual environment for `trace_analyzer/profile_vizualizer.ipynb`:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install plotly ipykernel pandas nbformat
```

Then in VS Code, open `trace_analyzer/profile_vizualizer.ipynb`, click **Select Kernel** (top-right), and choose `.venv`.
