/*
 * payroll.h
 * ---------
 * Shared definitions for the Employee Payroll Management System:
 *   - constants (limits, minimum wage, working days ...)
 *   - the data structures (Employee, Attendance, Payroll, History)
 *   - the functions written in payroll.c
 */
#ifndef PAYROLL_H
#define PAYROLL_H

/* ---------- Limits of our static arrays ---------- */
#define MAX_EMPLOYEES   200
#define MAX_ATTENDANCE  2000
#define MAX_PAYROLL     2000
#define MAX_HISTORY     3000

/* ---------- Company (printed on payslips and reports) ---------- */
#define COMPANY_NAME     "Kigali Smart Solutions Ltd"
#define CURRENCY         "RWF"

/* ---------- Payroll rules ---------- */
#define WORKING_DAYS     22        /* working days in one month          */
#define HOURS_PER_MONTH  176       /* used to compute the hourly rate     */
#define MAX_OVERTIME     60        /* maximum overtime hours in one month */
#define MIN_WAGE         50000.0   /* our minimum wage (shown in red)     */

/* ---------- Data files ---------- */
#define EMPLOYEE_FILE    "employees.dat"
#define ATTENDANCE_FILE  "attendance.dat"
#define PAYROLL_FILE     "payroll.dat"
#define HISTORY_FILE     "history.dat"

#define NUM_DEPARTMENTS  5
#define NUM_TYPES        3
#define NUM_STATUS       3

/* ---------- Data structures ---------- */
typedef struct {
    char   id[20];
    char   name[60];
    char   nationalId[30];
    char   department[20];
    char   jobTitle[40];
    char   type[20];          /* Permanent, Contract or Intern     */
    char   joinDate[12];      /* YYYY-MM-DD                        */
    char   bankAccount[30];
    double basicSalary;
    double transport;         /* fixed transport allowance         */
    double medical;           /* fixed medical allowance           */
    char   status[20];        /* Active, On Leave or Terminated    */
} Employee;

typedef struct {
    char   empId[20];
    char   month[10];         /* MM-YYYY */
    int    daysWorked;
    int    daysAbsent;
    double overtimeHours;
} Attendance;

typedef struct {
    char   empId[20];
    char   month[10];
    char   department[20];
    int    daysWorked;
    int    daysAbsent;
    double overtimeHours;

    /* earnings */
    double basicSalary;
    double housing;
    double transport;
    double medical;
    double bonusPercent;
    double bonus;
    double overtimePay;
    double gross;

    /* deductions */
    double incomeTax;
    double socialSecurity;
    double absenceDeduction;
    double loan;
    double totalDeductions;

    double net;
} Payroll;

typedef struct {
    char dateTime[25];        /* YYYY-MM-DD HH:MM:SS */
    char empId[20];
    char month[10];
    char action[200];
} History;

/* ---------- Global data (defined in payroll.c) ---------- */
extern Employee   employees[MAX_EMPLOYEES];
extern int        employeeCount;
extern Attendance attendances[MAX_ATTENDANCE];
extern int        attendanceCount;
extern Payroll    payrolls[MAX_PAYROLL];
extern int        payrollCount;
extern History    history[MAX_HISTORY];
extern int        historyCount;

extern const char *DEPARTMENTS[NUM_DEPARTMENTS];
extern const char *EMPLOYMENT_TYPES[NUM_TYPES];
extern const char *STATUSES[NUM_STATUS];

/* ---------- Files ---------- */
void loadAllData(void);
void saveAllData(void);
int  saveTextToFile(const char *fileName, const char *text);

/* ---------- Searching ---------- */
int findEmployee(const char *id);
int findEmployeeByNationalId(const char *nationalId);
void generateEmployeeId(char *out);
int findAttendance(const char *empId, const char *month);
int findPayroll(const char *empId, const char *month);

/* ---------- History ---------- */
void addHistory(const char *empId, const char *month, const char *action);

/* ---------- Validation helpers ---------- */
int textToDouble(const char *text, double *value);
int textToInt(const char *text, int *value);
int isValidDate(const char *date);
int isFutureDate(const char *date);
int isValidMonth(const char *month);
void getToday(char *out);
void getCurrentMonth(char *out);

/* ---------- Calculations ---------- */
double calculateIncomeTax(double gross);
void   calculatePayroll(const Employee *e, const Attendance *a,
                        double bonusPercent, double loan, Payroll *p);

/* ---------- Text for payslip and report ---------- */
void buildPayslipText(const Payroll *p, char *buffer, int size);
void buildReportText(const char *month, char *buffer, int size);

#endif
