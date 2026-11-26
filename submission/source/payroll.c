/*
 * payroll.c
 * ---------
 * Everything that is NOT graphical:
 *   - the arrays that hold our data
 *   - saving / loading the data files
 *   - searching, validation, history
 *   - salary calculation
 *   - building the payslip and report text
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "payroll.h"

/* ================================================================
 *  GLOBAL DATA
 * ================================================================ */
Employee   employees[MAX_EMPLOYEES];
int        employeeCount = 0;
Attendance attendances[MAX_ATTENDANCE];
int        attendanceCount = 0;
Payroll    payrolls[MAX_PAYROLL];
int        payrollCount = 0;
History    history[MAX_HISTORY];
int        historyCount = 0;

const char *DEPARTMENTS[NUM_DEPARTMENTS] = {"Finance", "IT", "Sales", "Operations", "HR"};
const char *EMPLOYMENT_TYPES[NUM_TYPES]  = {"Permanent", "Contract", "Intern"};
const char *STATUSES[NUM_STATUS]         = {"Active", "On Leave", "Terminated"};

/* ================================================================
 *  FILES  (binary files: first the number of records, then the records)
 * ================================================================ */

/* Reads one data file. If the file does not exist, count stays 0. */
static int loadFile(const char *fileName, void *array, int recordSize, int maxRecords)
{
    FILE *file = fopen(fileName, "rb");
    int count = 0;

    if (file == NULL) {
        return 0;               /* first run: no file yet, that's fine */
    }
    if (fread(&count, sizeof(int), 1, file) != 1 || count < 0 || count > maxRecords) {
        count = 0;              /* damaged file: start empty */
    } else {
        count = (int)fread(array, recordSize, count, file);
    }
    fclose(file);
    return count;
}

static void saveFile(const char *fileName, const void *array, int recordSize, int count)
{
    FILE *file = fopen(fileName, "wb");
    if (file == NULL) {
        printf("Could not save %s\n", fileName);
        return;
    }
    fwrite(&count, sizeof(int), 1, file);
    fwrite(array, recordSize, count, file);
    fclose(file);
}

void loadAllData(void)
{
    employeeCount   = loadFile(EMPLOYEE_FILE,   employees,   sizeof(Employee),   MAX_EMPLOYEES);
    attendanceCount = loadFile(ATTENDANCE_FILE, attendances, sizeof(Attendance), MAX_ATTENDANCE);
    payrollCount    = loadFile(PAYROLL_FILE,    payrolls,    sizeof(Payroll),    MAX_PAYROLL);
    historyCount    = loadFile(HISTORY_FILE,    history,     sizeof(History),    MAX_HISTORY);
}

void saveAllData(void)
{
    saveFile(EMPLOYEE_FILE,   employees,   sizeof(Employee),   employeeCount);
    saveFile(ATTENDANCE_FILE, attendances, sizeof(Attendance), attendanceCount);
    saveFile(PAYROLL_FILE,    payrolls,    sizeof(Payroll),    payrollCount);
    saveFile(HISTORY_FILE,    history,     sizeof(History),    historyCount);
}

/* Writes a text (payslip or report) into a .txt file. Returns 1 on success. */
int saveTextToFile(const char *fileName, const char *text)
{
    FILE *file = fopen(fileName, "w");
    if (file == NULL) {
        return 0;
    }
    fputs(text, file);
    fclose(file);
    return 1;
}

/* ================================================================
 *  SEARCHING  (each function returns the index, or -1 if not found)
 * ================================================================ */
int findEmployee(const char *id)
{
    int i;
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].id, id) == 0) return i;
    }
    return -1;
}

/* Proposes the next free employee ID: EMP001, EMP002, ... */
void generateEmployeeId(char *out)
{
    int number = 1;
    do {
        sprintf(out, "EMP%03d", number);
        number++;
    } while (findEmployee(out) != -1);
}

int findEmployeeByNationalId(const char *nationalId)
{
    int i;
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].nationalId, nationalId) == 0) return i;
    }
    return -1;
}

int findAttendance(const char *empId, const char *month)
{
    int i;
    for (i = 0; i < attendanceCount; i++) {
        if (strcmp(attendances[i].empId, empId) == 0 &&
            strcmp(attendances[i].month, month) == 0) return i;
    }
    return -1;
}

int findPayroll(const char *empId, const char *month)
{
    int i;
    for (i = 0; i < payrollCount; i++) {
        if (strcmp(payrolls[i].empId, empId) == 0 &&
            strcmp(payrolls[i].month, month) == 0) return i;
    }
    return -1;
}

/* ================================================================
 *  HISTORY
 * ================================================================ */
void addHistory(const char *empId, const char *month, const char *action)
{
    History h;
    time_t now = time(NULL);
    int i;

    strftime(h.dateTime, sizeof(h.dateTime), "%Y-%m-%d %H:%M:%S", localtime(&now));
    snprintf(h.empId,  sizeof(h.empId),  "%s", empId);
    snprintf(h.month,  sizeof(h.month),  "%s", (month[0] == '\0') ? "-" : month);
    snprintf(h.action, sizeof(h.action), "%s", action);

    /* If the list is full, forget the oldest entry */
    if (historyCount == MAX_HISTORY) {
        for (i = 1; i < MAX_HISTORY; i++) {
            history[i - 1] = history[i];
        }
        historyCount--;
    }
    history[historyCount] = h;
    historyCount++;
}

/* ================================================================
 *  VALIDATION HELPERS
 * ================================================================ */

/* Converts text to a number. Returns 1 if the text is a valid number. */
int textToDouble(const char *text, double *value)
{
    char *end;
    if (text[0] == '\0') return 0;
    *value = strtod(text, &end);
    return (*end == '\0');
}

int textToInt(const char *text, int *value)
{
    char *end;
    if (text[0] == '\0') return 0;
    *value = (int)strtol(text, &end, 10);
    return (*end == '\0');
}

static int allDigits(const char *text, int start, int length)
{
    int i;
    for (i = start; i < start + length; i++) {
        if (!isdigit((unsigned char)text[i])) return 0;
    }
    return 1;
}

/* Checks a date written as YYYY-MM-DD */
int isValidDate(const char *date)
{
    int year, month, day;
    int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    if (strlen(date) != 10 || date[4] != '-' || date[7] != '-') return 0;
    if (!allDigits(date, 0, 4) || !allDigits(date, 5, 2) || !allDigits(date, 8, 2)) return 0;

    sscanf(date, "%d-%d-%d", &year, &month, &day);
    if (year < 1900 || month < 1 || month > 12) return 0;

    /* leap year: February has 29 days */
    if ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) {
        daysInMonth[1] = 29;
    }
    return (day >= 1 && day <= daysInMonth[month - 1]);
}

/* Today's date as YYYY-MM-DD */
void getToday(char *out)
{
    time_t now = time(NULL);
    strftime(out, 12, "%Y-%m-%d", localtime(&now));
}

/* Current month as MM-YYYY */
void getCurrentMonth(char *out)
{
    time_t now = time(NULL);
    strftime(out, 10, "%m-%Y", localtime(&now));
}

/* Dates in the format YYYY-MM-DD can be compared like normal strings */
int isFutureDate(const char *date)
{
    char today[12];
    getToday(today);
    return strcmp(date, today) > 0;
}

/* Checks a pay month written as MM-YYYY */
int isValidMonth(const char *month)
{
    int m, y;
    if (strlen(month) != 7 || month[2] != '-') return 0;
    if (!allDigits(month, 0, 2) || !allDigits(month, 3, 4)) return 0;
    sscanf(month, "%d-%d", &m, &y);
    return (m >= 1 && m <= 12 && y >= 1900 && y <= 2100);
}

/* ================================================================
 *  CALCULATIONS
 * ================================================================ */

/* Progressive tax:  0% on first 60,000 | 20% on next 40,000 | 30% above 100,000 */
double calculateIncomeTax(double gross)
{
    double tax = 0;

    if (gross > 100000) {
        tax = 40000 * 0.20 + (gross - 100000) * 0.30;
    } else if (gross > 60000) {
        tax = (gross - 60000) * 0.20;
    }
    return tax;
}

/* Fills the Payroll structure 'p' using the employee and the attendance record */
void calculatePayroll(const Employee *e, const Attendance *a,
                      double bonusPercent, double loan, Payroll *p)
{
    double basic = e->basicSalary;

    memset(p, 0, sizeof(Payroll));
    strcpy(p->empId, e->id);
    strcpy(p->month, a->month);
    strcpy(p->department, e->department);
    p->daysWorked    = a->daysWorked;
    p->daysAbsent    = a->daysAbsent;
    p->overtimeHours = a->overtimeHours;

    /* ---- earnings ---- */
    p->basicSalary  = basic;
    p->housing      = basic * 0.15;
    p->transport    = e->transport;
    p->medical      = e->medical;
    p->bonusPercent = bonusPercent;
    p->bonus        = basic * bonusPercent / 100.0;
    p->overtimePay  = a->overtimeHours * (basic / HOURS_PER_MONTH) * 1.5;
    p->gross = basic + p->housing + p->transport + p->medical + p->bonus + p->overtimePay;

    /* ---- deductions ---- */
    p->incomeTax        = calculateIncomeTax(p->gross);
    p->socialSecurity   = basic * 0.03;
    p->absenceDeduction = a->daysAbsent * (basic / WORKING_DAYS);
    p->loan             = loan;
    p->totalDeductions  = p->incomeTax + p->socialSecurity + p->absenceDeduction + p->loan;

    p->net = p->gross - p->totalDeductions;
}

/* ================================================================
 *  PAYSLIP AND REPORT TEXT
 * ================================================================ */

/* Adds one line at the end of the buffer (only if there is still space) */
static void addLine(char *buffer, int size, const char *line)
{
    if ((int)(strlen(buffer) + strlen(line)) < size - 1) {
        strcat(buffer, line);
    }
}

void buildPayslipText(const Payroll *p, char *buffer, int size)
{
    char line[200], label[40];
    int index = findEmployee(p->empId);
    const Employee *e;

    buffer[0] = '\0';
    if (index < 0) {                       /* safety check */
        addLine(buffer, size, "Employee not found.\n");
        return;
    }
    e = &employees[index];
    addLine(buffer, size, "==================================================\n");
    sprintf(line, "  %s\n", COMPANY_NAME);
    addLine(buffer, size, line);
    sprintf(line, "  PAYSLIP - Pay month: %s   (amounts in %s)\n", p->month, CURRENCY);
    addLine(buffer, size, line);
    addLine(buffer, size, "==================================================\n");

    sprintf(line, "Employee ID    : %s\n", e->id);              addLine(buffer, size, line);
    sprintf(line, "Name           : %s\n", e->name);            addLine(buffer, size, line);
    sprintf(line, "National ID    : %s\n", e->nationalId);      addLine(buffer, size, line);
    sprintf(line, "Department     : %s\n", p->department);      addLine(buffer, size, line);
    sprintf(line, "Job title      : %s\n", e->jobTitle);        addLine(buffer, size, line);
    sprintf(line, "Employment type: %s\n", e->type);            addLine(buffer, size, line);
    sprintf(line, "Bank account   : %s\n", e->bankAccount);     addLine(buffer, size, line);
    sprintf(line, "Days worked: %d   Days absent: %d   Overtime: %.1f h\n",
            p->daysWorked, p->daysAbsent, p->overtimeHours);
    addLine(buffer, size, line);

    addLine(buffer, size, "--------------------------------------------------\n");
    addLine(buffer, size, "EARNINGS\n");
    sprintf(line, "  Basic salary             %15.2f\n", p->basicSalary);  addLine(buffer, size, line);
    sprintf(line, "  Housing allowance (15%%)  %15.2f\n", p->housing);     addLine(buffer, size, line);
    sprintf(line, "  Transport allowance      %15.2f\n", p->transport);    addLine(buffer, size, line);
    sprintf(line, "  Medical allowance        %15.2f\n", p->medical);      addLine(buffer, size, line);
    sprintf(label, "Performance bonus (%.0f%%)", p->bonusPercent);
    sprintf(line, "  %-25s%15.2f\n", label, p->bonus);
    addLine(buffer, size, line);
    sprintf(line, "  Overtime pay             %15.2f\n", p->overtimePay);  addLine(buffer, size, line);
    sprintf(line, "  GROSS SALARY             %15.2f\n", p->gross);        addLine(buffer, size, line);

    addLine(buffer, size, "--------------------------------------------------\n");
    addLine(buffer, size, "DEDUCTIONS\n");
    sprintf(line, "  Income tax               %15.2f\n", p->incomeTax);        addLine(buffer, size, line);
    sprintf(line, "  Social security (3%%)     %15.2f\n", p->socialSecurity);  addLine(buffer, size, line);
    sprintf(line, "  Absence deduction        %15.2f\n", p->absenceDeduction); addLine(buffer, size, line);
    sprintf(line, "  Loan repayment           %15.2f\n", p->loan);             addLine(buffer, size, line);
    sprintf(line, "  TOTAL DEDUCTIONS         %15.2f\n", p->totalDeductions);  addLine(buffer, size, line);

    addLine(buffer, size, "==================================================\n");
    sprintf(line, "  NET SALARY               %15.2f\n", p->net);              addLine(buffer, size, line);
    addLine(buffer, size, "==================================================\n");
}

void buildReportText(const char *month, char *buffer, int size)
{
    char line[300];
    int i, d;
    int activeCount = 0, onLeaveCount = 0, paidCount = 0, absentCount = 0;
    int perDepartment[NUM_DEPARTMENTS] = {0};
    double costPerDepartment[NUM_DEPARTMENTS] = {0};
    double totalGross = 0, totalDeductions = 0, totalNet = 0;
    double totalTax = 0, totalSocial = 0;
    int bestPayroll = -1, bestDepartment = -1;

    buffer[0] = '\0';
    addLine(buffer, size, "======================================================\n");
    sprintf(line, "  %s\n", COMPANY_NAME);
    addLine(buffer, size, line);
    sprintf(line, "  PAYROLL SUMMARY REPORT - %s   (amounts in %s)\n", month, CURRENCY);
    addLine(buffer, size, line);
    addLine(buffer, size, "======================================================\n\n");

    /* ---- 1. employees ---- */
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].status, "Terminated") == 0) continue;
        if (strcmp(employees[i].status, "Active") == 0) activeCount++;
        else onLeaveCount++;
        for (d = 0; d < NUM_DEPARTMENTS; d++) {
            if (strcmp(employees[i].department, DEPARTMENTS[d]) == 0) perDepartment[d]++;
        }
    }
    addLine(buffer, size, "1. EMPLOYEES\n");
    sprintf(line, "   Total active employees : %d  (Active: %d, On Leave: %d)\n",
            activeCount + onLeaveCount, activeCount, onLeaveCount);
    addLine(buffer, size, line);
    addLine(buffer, size, "   Employees per department:\n");
    for (d = 0; d < NUM_DEPARTMENTS; d++) {
        sprintf(line, "      %-12s : %d\n", DEPARTMENTS[d], perDepartment[d]);
        addLine(buffer, size, line);
    }

    /* ---- 2 and 3. money totals for this month ---- */
    for (i = 0; i < payrollCount; i++) {
        if (strcmp(payrolls[i].month, month) != 0) continue;
        paidCount++;
        totalGross      += payrolls[i].gross;
        totalDeductions += payrolls[i].totalDeductions;
        totalNet        += payrolls[i].net;
        totalTax        += payrolls[i].incomeTax;
        totalSocial     += payrolls[i].socialSecurity;

        if (bestPayroll == -1 || payrolls[i].net > payrolls[bestPayroll].net) {
            bestPayroll = i;
        }
        for (d = 0; d < NUM_DEPARTMENTS; d++) {
            if (strcmp(payrolls[i].department, DEPARTMENTS[d]) == 0) {
                costPerDepartment[d] += payrolls[i].gross;
            }
        }
    }

    sprintf(line, "\n2. PAYROLL TOTALS  (%d employee(s) paid)\n", paidCount);
    addLine(buffer, size, line);
    sprintf(line, "   Total gross salary     : %15.2f\n", totalGross);      addLine(buffer, size, line);
    sprintf(line, "   Total deductions       : %15.2f\n", totalDeductions); addLine(buffer, size, line);
    sprintf(line, "   Total net salary paid  : %15.2f\n", totalNet);        addLine(buffer, size, line);

    addLine(buffer, size, "\n3. AMOUNTS TO REMIT\n");
    sprintf(line, "   Total income tax       : %15.2f\n", totalTax);        addLine(buffer, size, line);
    sprintf(line, "   Total social security  : %15.2f\n", totalSocial);     addLine(buffer, size, line);

    /* ---- 4. highlights ---- */
    addLine(buffer, size, "\n4. HIGHLIGHTS\n");
    if (bestPayroll == -1) {
        addLine(buffer, size, "   No salary has been calculated for this month yet.\n");
    } else {
        int e = findEmployee(payrolls[bestPayroll].empId);
        snprintf(line, sizeof(line), "   Highest-paid employee  : %s (%s) - net %.2f\n",
                 (e >= 0) ? employees[e].name : "?", payrolls[bestPayroll].empId,
                 payrolls[bestPayroll].net);
        addLine(buffer, size, line);

        for (d = 0; d < NUM_DEPARTMENTS; d++) {
            if (bestDepartment == -1 || costPerDepartment[d] > costPerDepartment[bestDepartment]) {
                bestDepartment = d;
            }
        }
        sprintf(line, "   Highest payroll cost   : %s department (gross %.2f)\n",
                DEPARTMENTS[bestDepartment], costPerDepartment[bestDepartment]);
        addLine(buffer, size, line);
    }

    addLine(buffer, size, "\n   Employees with more than 3 absent days:\n");
    for (i = 0; i < attendanceCount; i++) {
        if (strcmp(attendances[i].month, month) == 0 && attendances[i].daysAbsent > 3) {
            int e = findEmployee(attendances[i].empId);
            /* %.19s / %.59s = print at most 19 / 59 characters (the field sizes) */
            snprintf(line, sizeof(line), "      - %.19s  %.59s  (%d days)\n",
                     attendances[i].empId, (e >= 0) ? employees[e].name : "?",
                     attendances[i].daysAbsent);
            addLine(buffer, size, line);
            absentCount++;
        }
    }
    if (absentCount == 0) {
        addLine(buffer, size, "      (none)\n");
    }
    addLine(buffer, size, "\n======================================================\n");
}
