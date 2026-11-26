# Employee Payroll Management System (C + GTK 3)

Author: Dusabimana Hozana (20261SEN016), AUCA, C Programming, Final Project.

## 1. Run it without a compiler (ready-to-run version)
1. Unzip `PayrollSystem.zip` anywhere (e.g. the Desktop).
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
| `package.sh`  | Builds the ready-to-run folder `dist/PayrollSystem` and `PayrollSystem.zip` |
| `sample_data/`| Sample data files, plus an exported payslip and report |

## 3. Build from source
Requirements: MSYS2 with the UCRT64 GTK 3 package (`pacman -S mingw-w64-ucrt-x86_64-gtk3 mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf`).

**Option A:** double-click `build.bat` (edit `MSYS_DIR` inside if MSYS2 is not in `D:\mysys\ucrt64`).

**Option B:** in the *MSYS2 UCRT64* terminal:
```
gcc -Wall -Wextra -o payroll.exe main.c payroll.c $(pkg-config --cflags --libs gtk+-3.0)
./payroll.exe
```
**Make the ready-to-run package:** `bash package.sh`

## 4. Tabs
1. **Employees**: Add, Update Selected, Edit Allowances (transport/medical), Remove (marks the employee Terminated).
   Colours: grey = Terminated, blue = Intern, red = basic salary below the minimum wage (50,000 RWF).
2. **Attendance**: days worked, days absent, overtime (worked + absent <= 22, overtime 0-60).
3. **Salary & Deductions**: calculates the salary (bonus 0-20 %, loan repayment), deductions table, all payroll records.
   The same employee cannot be paid twice in one month.
4. **Payslip**: shows the payslip in a popup and exports it to `payslip_<ID>_<MM-YYYY>.txt`.
5. **History**: every operation with date and time, filter by employee ID or pay month.
6. **Report**: monthly summary, exported to `report_<MM-YYYY>.txt`.

## 5. Formulas
- Housing = 15 % of basic, Bonus = bonus % of basic
- Overtime pay = hours x (basic / 176) x 1.5
- Gross = basic + housing + transport + medical + bonus + overtime pay
- Income tax (on gross): 0 % up to 60,000, 20 % from 60,000 to 100,000, 30 % above 100,000
- Social security = 3 % of basic
- Absence deduction = days absent x (basic / 22)
- Net = gross - (tax + social security + absence + loan)

## 6. Data files
`employees.dat`, `attendance.dat`, `payroll.dat`, `history.dat` (binary). They are saved after every change and when
the window closes, and loaded at start-up. If they don't exist yet (first run), the program simply starts empty.
