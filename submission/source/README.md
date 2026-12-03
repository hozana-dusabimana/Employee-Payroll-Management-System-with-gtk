# Employee Payroll Management System (C + GTK 3)

Author: Dusabimana Hozana (20261SEN016), AUCA, C Programming, Final Project.

## 1. Run it without a compiler (ready-to-run version)
1. Unzip `20261SEN016_PayrollSystem.zip` anywhere (e.g. the Desktop).
2. Open the folder `PayrollSystem` and double-click **`payroll.exe`**.

All the GTK library files (.dll), icons and image loaders are inside the folder, so nothing else
has to be installed. The folder already contains sample data (6 employees, payroll of 11-2026).
To start with an empty company, delete the four `.dat` files.

## 2. Source files
| File          | What it contains |
|---------------|------------------|
| `payroll.h`   | Constants (minimum wage, 22 working days ...) and the structures `Employee`, `Attendance`, `Payroll`, `History` |
| `payroll.c`   | Non-GUI code: arrays, saving/loading files, searching, validation, salary calculation, payslip and report text |
| `main.c`      | GTK 3 interface: main window with 6 tabs, dialogs and tables |
| `build.bat`   | Compiles and runs the program (development) |
| `package.sh`  | Builds the ready-to-run folder `dist/PayrollSystem` and `20261SEN016_PayrollSystem.zip` |
| `sample_data/`| Sample data files, plus an exported payslip and report |

## 3. Build from source
Requirements: MSYS2 with the UCRT64 GTK 3 package (`pacman -S mingw-w64-ucrt-x86_64-gtk3 mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf`).

**Option A:** double-click `build.bat` (edit `MSYS_DIR` inside if MSYS2 is not in `D:\mysys\ucrt64`).

**Option B:** in the *MSYS2 UCRT64* terminal:
```
gcc -Wall -Wextra -o payroll.exe main.c payroll.c $(pkg-config --cflags --libs gtk+-3.0)
./payroll.exe
```
## 4. How the ready-to-run package (`dist` folder) is made
Run this in the VS Code terminal or the MSYS2 UCRT64 terminal:
```
bash package.sh
```
The script deletes any old `dist` folder and builds a new one in 6 steps:

1. **Compile the program**
   ```
   gcc -Wall -O2 -mwindows -o dist/PayrollSystem/payroll.exe main.c payroll.c $(pkg-config --cflags --libs gtk+-3.0)
   ```
   `-O2` makes the program a little faster; `-mwindows` means no black console window opens behind it.
2. **Copy the DLL files.** `payroll.exe` cannot run alone: the GTK code is in separate library
   files (`.dll`). `ldd payroll.exe` lists every DLL the program uses, `grep` keeps only the
   MSYS2 ones (Windows already has its own), and `cp` copies them next to `payroll.exe` (47 DLLs).
   Windows always looks for DLLs in the program's own folder first.
3. **Copy the image loaders** (`lib/gdk-pixbuf-2.0`), which GTK uses to read PNG/SVG icons.
4. **Copy the icons and GTK settings** (`share/icons`, `share/glib-2.0/schemas`).
5. **Copy this README and the sample data** (`sample_data/*.dat`).
6. **Make the zip** `dist/20261SEN016_PayrollSystem.zip` with PowerShell `Compress-Archive`.

Result:
```
dist/
├── PayrollSystem/        (about 54 MB)
│   ├── payroll.exe
│   ├── libgtk-3-0.dll ... (47 DLLs)
│   ├── lib/gdk-pixbuf-2.0/   (image loaders)
│   ├── share/icons/          (icons)
│   ├── *.dat                 (sample data)
│   └── README.md
└── 20261SEN016_PayrollSystem.zip     (about 23 MB)
```
The package was tested with only the Windows system folders in the PATH (no MSYS2), so it runs
on any Windows PC without a compiler. After changing the code, run `bash package.sh` again.
If MSYS2 is not in `D:\mysys\ucrt64`, change the line `MSYS=/d/mysys/ucrt64` at the top of the script.

## 5. Tabs
1. **Employees**: Add, Update Selected, Edit Allowances (transport/medical), Remove (marks the employee Terminated).
   Colours: grey = Terminated, blue = Intern, red = basic salary below the minimum wage (50,000 RWF).
2. **Attendance**: days worked, days absent, overtime (worked + absent <= 22, overtime 0-60).
3. **Salary & Deductions**: calculates the salary (bonus 0-20 %, loan repayment), deductions table, all payroll records.
   The same employee cannot be paid twice in one month.
4. **Payslip**: shows the payslip in a popup. **Export to Text File** opens a "Save As" window so you choose the folder; the suggested name is `payslip_<ID>_<MM-YYYY>.txt`.
5. **History**: every operation with date and time, filter by employee ID or pay month.
6. **Report**: monthly summary. Export also opens "Save As"; the suggested name is `report_<MM-YYYY>.txt`.

**Desktop notifications (Windows):** while the program runs, an icon sits in the notification area (next to the clock)
and Windows shows a pop-up message when an employee is registered or terminated, a salary is calculated, or a payslip
or report is exported. At start-up it also reminds you how many employees have not been paid for the current month yet.

## 6. Formulas
- Housing = 15 % of basic, Bonus = bonus % of basic
- Overtime pay = hours x (basic / 176) x 1.5
- Gross = basic + housing + transport + medical + bonus + overtime pay
- Income tax (on gross): 0 % up to 60,000, 20 % from 60,000 to 100,000, 30 % above 100,000
- Social security = 3 % of basic
- Absence deduction = days absent x (basic / 22)
- Net = gross - (tax + social security + absence + loan)

## 7. Data files
`employees.dat`, `attendance.dat`, `payroll.dat`, `history.dat` (binary). They are saved after every change and when
the window closes, and loaded at start-up. If they don't exist yet (first run), the program simply starts empty.
