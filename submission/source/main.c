/*
 * main.c
 * ------
 * The graphical part (GTK 3) of the Employee Payroll Management System.
 *
 * The main window has 6 tabs:
 *   1. Employees            (add, update, remove, edit allowances)
 *   2. Attendance           (days worked, days absent, overtime)
 *   3. Salary & Deductions  (calculate salary, deductions table)
 *   4. Payslip              (show + export payslip)
 *   5. History              (all operations, with a filter)
 *   6. Report               (monthly summary + export)
 *
 * The program also shows desktop notifications (Windows pop-up messages)
 * for the important events: see the section "DESKTOP NOTIFICATIONS".
 */
#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>

/* Only needed for the desktop notifications. These two must come BEFORE
   payroll.h, because Windows also uses the word CURRENCY for something else. */
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#include "payroll.h"

/* ================================================================
 *  GLOBAL WIDGETS (we need them in many functions)
 * ================================================================ */
static GtkWidget *mainWindow;

/* Employees tab */
static GtkWidget    *employeeTree;
static GtkListStore *employeeStore;
static GtkWidget    *showTerminatedCheck;

/* Attendance tab */
static GtkWidget    *attIdEntry, *attMonthEntry, *attWorkedEntry, *attAbsentEntry, *attOvertimeEntry;
static GtkListStore *attendanceStore;

/* Salary tab */
static GtkWidget    *salIdEntry, *salMonthEntry, *salBonusEntry, *salLoanEntry;
static GtkWidget    *deductionLabel;
static GtkListStore *deductionStore;
static GtkListStore *payrollStore;

/* Payslip and report tabs */
static GtkWidget *slipIdEntry, *slipMonthEntry;
static GtkWidget *reportMonthEntry;

/* History tab */
static GtkWidget    *historyFilterCombo, *historyFilterEntry;
static GtkListStore *historyStore;

/* Dashboard page */
#define CHART_MONTHS 6
static GtkWidget    *pageStack;
static GtkWidget    *dashEmployeeCombo, *dashMonthEntry, *dashWorkedEntry, *dashAbsentEntry, *dashOvertimeEntry;
static GtkWidget    *dashSearchEntry, *dashChartArea;
static GtkWidget    *dashTotalValue, *dashTotalSub, *dashRecordedValue, *dashRecordedSub;
static GtkWidget    *dashAbsentValue, *dashAbsentSub, *dashPayrollValue, *dashPayrollSub;
static GtkWidget    *dashRateLabel;
static GtkWidget    *dashDateLabel, *dashDatePopover;
static char   dashMonth[10] = "";   /* month shown on the dashboard (MM-YYYY) */
static GtkListStore *dashRecentStore;
static char   chartLabels[CHART_MONTHS][10];
static double chartWorked[CHART_MONTHS], chartAbsent[CHART_MONTHS], chartRate[CHART_MONTHS];
static int    chartRecords[CHART_MONTHS];

/* ================================================================
 *  DESKTOP NOTIFICATIONS
 *  The program puts a small icon in the Windows notification area
 *  (next to the clock). Windows can then show a pop-up message for
 *  that icon, even when our window is minimised or hidden behind
 *  another program.
 * ================================================================ */
#ifdef _WIN32
static NOTIFYICONDATAW trayIcon;         /* describes our icon to Windows */
static int trayIconAdded = 0;

/* Windows wants "wide" characters, GTK gives us UTF-8 text.
   size = number of characters that fit in out; longer text is cut. */
static void toWideText(const char *text, WCHAR *out, int size)
{
    memset(out, 0, size * sizeof(WCHAR));
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out, size - 1);
}

/* Called once at start-up: adds the icon to the notification area */
static void startNotifications(void)
{
    memset(&trayIcon, 0, sizeof(trayIcon));
    trayIcon.cbSize = sizeof(trayIcon);
    /* an invisible window: Windows needs one as the owner of the icon */
    trayIcon.hWnd   = CreateWindowExW(0, L"STATIC", L"Payroll notifications", 0,
                                      0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    trayIcon.uID    = 1;
    trayIcon.uFlags = NIF_ICON | NIF_TIP;
    trayIcon.hIcon  = LoadIcon(NULL, IDI_APPLICATION);
    toWideText("Employee Payroll Management System", trayIcon.szTip,
               sizeof(trayIcon.szTip) / sizeof(WCHAR));

    trayIconAdded = Shell_NotifyIconW(NIM_ADD, &trayIcon);
    if (!trayIconAdded) {
        g_warning("Desktop notifications are not available.");
    }
}

/* Shows a pop-up message with a title on the desktop */
static void showNotification(const char *title, const char *message)
{
    if (!trayIconAdded) return;

    trayIcon.uFlags      = NIF_INFO;
    trayIcon.dwInfoFlags = NIIF_INFO;
    toWideText(title,   trayIcon.szInfoTitle, sizeof(trayIcon.szInfoTitle) / sizeof(WCHAR));
    toWideText(message, trayIcon.szInfo,      sizeof(trayIcon.szInfo) / sizeof(WCHAR));
    if (!Shell_NotifyIconW(NIM_MODIFY, &trayIcon)) {
        g_warning("Could not show the notification \"%s\".", title);
    }
}

/* Called when the program closes: removes the icon again */
static void stopNotifications(void)
{
    if (!trayIconAdded) return;
    Shell_NotifyIconW(NIM_DELETE, &trayIcon);
    DestroyWindow(trayIcon.hWnd);
    trayIconAdded = 0;
}
#else
/* Other systems: the program still works, only without notifications */
static void startNotifications(void) { }
static void showNotification(const char *title, const char *message) { (void)title; (void)message; }
static void stopNotifications(void) { }
#endif

/* ================================================================
 *  SMALL HELPER FUNCTIONS
 * ================================================================ */

/* Shows a simple message box (information or error) */
static void showMessage(GtkMessageType type, const char *title, const char *message)
{
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(mainWindow), GTK_DIALOG_MODAL,
                                               type, GTK_BUTTONS_OK, "%s", message);
    gtk_window_set_title(GTK_WINDOW(dialog), title);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static void showError(const char *message) { showMessage(GTK_MESSAGE_ERROR, "Error", message); }
static void showInfo(const char *message)  { showMessage(GTK_MESSAGE_INFO, "Success", message); }

/* Asks a Yes/No question. Returns 1 if the user clicked "Yes". */
static int askConfirmation(const char *message)
{
    int answer;
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(mainWindow), GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
                                               "%s", message);
    gtk_window_set_title(GTK_WINDOW(dialog), "Please confirm");
    answer = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return answer == GTK_RESPONSE_YES;
}

/* Copies the text of an entry into 'out' and removes spaces at both ends */
static void getEntryText(GtkWidget *entry, char *out, int size)
{
    snprintf(out, size, "%s", gtk_entry_get_text(GTK_ENTRY(entry)));
    g_strstrip(out);
}

/* Copies the selected text of a combo box into 'out' */
static void getComboText(GtkWidget *combo, char *out, int size)
{
    gchar *text = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(combo));
    snprintf(out, size, "%s", (text != NULL) ? text : "");
    g_free(text);
}

/* Creates a combo box with the given items and selects 'selected' */
static GtkWidget *createCombo(const char *items[], int count, const char *selected)
{
    int i;
    GtkWidget *combo = gtk_combo_box_text_new();
    for (i = 0; i < count; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), items[i]);
        if (strcmp(items[i], selected) == 0) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(combo), i);
        }
    }
    if (gtk_combo_box_get_active(GTK_COMBO_BOX(combo)) == -1) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    }
    return combo;
}

/* Adds "Label: [entry]" in a row of a grid and returns the entry */
static GtkWidget *addEntryRow(GtkWidget *grid, int row, const char *label, const char *value)
{
    GtkWidget *text  = gtk_label_new(label);
    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_halign(text, GTK_ALIGN_END);
    gtk_entry_set_text(GTK_ENTRY(entry), value);
    gtk_widget_set_hexpand(entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), text,  0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), entry, 1, row, 1, 1);
    return entry;
}

/* Adds "Label: [combo]" in a row of a grid and returns the combo box */
static GtkWidget *addComboRow(GtkWidget *grid, int row, const char *label,
                              const char *items[], int count, const char *selected)
{
    GtkWidget *text  = gtk_label_new(label);
    GtkWidget *combo = createCombo(items, count, selected);
    gtk_widget_set_halign(text, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), text,  0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), combo, 1, row, 1, 1);
    return combo;
}

static GtkWidget *createGrid(void)
{
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 10);
    return grid;
}

/* Creates a dialog with a Cancel button and an OK button called okLabel,
   and puts 'grid' inside it */
static GtkWidget *createFormDialog(const char *title, GtkWidget *grid, const char *okLabel)
{
    GtkWidget *dialog = gtk_dialog_new_with_buttons(title, GTK_WINDOW(mainWindow), GTK_DIALOG_MODAL,
                                                    "_Cancel", GTK_RESPONSE_CANCEL,
                                                    okLabel,    GTK_RESPONSE_OK, NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_add(GTK_CONTAINER(content), grid);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);
    gtk_widget_show_all(dialog);
    return dialog;
}

/*
 * Creates a table (GtkTreeView) with 'count' text columns.
 * The list store has ONE EXTRA hidden column (number 'count') that holds
 * the text colour of the row ("red", "blue", "grey" or NULL = normal).
 */
static GtkWidget *createTable(const char *titles[], int count, GtkListStore **storeOut)
{
    int i;
    GType types[20];
    GtkListStore *store;
    GtkWidget *tree;

    for (i = 0; i <= count; i++) {
        types[i] = G_TYPE_STRING;
    }
    store = gtk_list_store_newv(count + 1, types);
    tree  = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
    g_object_unref(store);          /* the tree view keeps it alive */

    for (i = 0; i < count; i++) {
        GtkCellRenderer   *renderer = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *column   = gtk_tree_view_column_new_with_attributes(
            titles[i], renderer, "text", i, "foreground", count, NULL);
        gtk_tree_view_column_set_resizable(column, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(tree), column);
    }
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(tree), GTK_TREE_VIEW_GRID_LINES_BOTH);

    *storeOut = store;
    return tree;
}

/* Puts a widget in a scrolled window (so big tables get scroll bars) */
static GtkWidget *makeScrollable(GtkWidget *widget)
{
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), widget);
    gtk_widget_set_vexpand(scroll, TRUE);
    return scroll;
}

static GtkWidget *createButton(const char *label, GCallback function)
{
    GtkWidget *button = gtk_button_new_with_label(label);
    g_signal_connect(button, "clicked", function, NULL);
    return button;
}

/* Converts money to text like "125000.00" */
static void money(double value, char *out)
{
    sprintf(out, "%.2f", value);
}

/* ================================================================
 *  REFRESHING THE TABLES
 * ================================================================ */
/* ---------- Employee ID hints ----------
 * Every "Employee ID" box shows a list of matching employees while typing.
 * Column 0 = ID (put in the box), column 1 = text shown in the list. */
static GtkListStore *idHintStore = NULL;

static void refreshIdHints(void)
{
    int i;
    char text[200];

    if (idHintStore == NULL) return;
    gtk_list_store_clear(idHintStore);
    for (i = 0; i < employeeCount; i++) {
        snprintf(text, sizeof(text), "%s  -  %s  (%s%s)", employees[i].id, employees[i].name,
                 employees[i].department, strcmp(employees[i].status, "Terminated") == 0 ? ", Terminated" : "");
        gtk_list_store_insert_with_values(idHintStore, NULL, -1, 0, employees[i].id, 1, text, -1);
    }
}

/* A row matches when the typed text is found in the ID or the name (upper/lower case ignored) */
static gboolean idHintMatch(GtkEntryCompletion *completion, const char *key, GtkTreeIter *iter, gpointer data)
{
    char *label = NULL, *lowLabel, *lowKey;
    gboolean found;

    gtk_tree_model_get(GTK_TREE_MODEL(idHintStore), iter, 1, &label, -1);
    lowLabel = g_utf8_strdown(label, -1);
    lowKey = g_utf8_strdown(key, -1);
    found = (strstr(lowLabel, lowKey) != NULL);
    g_free(lowLabel); g_free(lowKey); g_free(label);
    return found;
}

/* Clicking a hint puts only the employee ID in the box */
static gboolean onIdHintSelected(GtkEntryCompletion *completion, GtkTreeModel *model, GtkTreeIter *iter, gpointer data)
{
    char *id = NULL;
    GtkWidget *entry = gtk_entry_completion_get_entry(completion);

    gtk_tree_model_get(model, iter, 0, &id, -1);
    gtk_entry_set_text(GTK_ENTRY(entry), id);
    gtk_editable_set_position(GTK_EDITABLE(entry), -1);
    g_free(id);
    return TRUE;
}

static void addIdHints(GtkWidget *entry)
{
    GtkEntryCompletion *completion = gtk_entry_completion_new();
    GtkCellRenderer *cell = gtk_cell_renderer_text_new();

    if (idHintStore == NULL) {
        idHintStore = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
        refreshIdHints();
    }
    gtk_entry_completion_set_model(completion, GTK_TREE_MODEL(idHintStore));
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(completion), cell, TRUE);
    gtk_cell_layout_add_attribute(GTK_CELL_LAYOUT(completion), cell, "text", 1);
    gtk_entry_completion_set_match_func(completion, idHintMatch, NULL, NULL);
    gtk_entry_completion_set_minimum_key_length(completion, 1);
    gtk_entry_completion_set_popup_completion(completion, TRUE);
    g_signal_connect(completion, "match-selected", G_CALLBACK(onIdHintSelected), NULL);
    gtk_entry_set_completion(GTK_ENTRY(entry), completion);
    g_object_unref(completion);

    if (employeeCount > 0) {
        char hint[80];
        snprintf(hint, sizeof(hint), "e.g. %s  (type an ID or a name)", employees[0].id);
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), hint);
    } else {
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Register an employee first");
    }
    gtk_widget_set_tooltip_text(entry, "Start typing an employee ID or name, then pick from the list");
}

static void refreshEmployeeTable(void)
{
    int i;
    char salary[30];
    int showTerminated = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(showTerminatedCheck));

    gtk_list_store_clear(employeeStore);
    for (i = 0; i < employeeCount; i++) {
        Employee *e = &employees[i];
        const char *color = NULL;
        int terminated = (strcmp(e->status, "Terminated") == 0);

        if (terminated && !showTerminated) continue;   /* hidden from the active table */

        if (terminated)                              color = "grey";
        else if (e->basicSalary < MIN_WAGE)          color = "red";
        else if (strcmp(e->type, "Intern") == 0)     color = "blue";

        money(e->basicSalary, salary);
        gtk_list_store_insert_with_values(employeeStore, NULL, -1,
            0, e->id, 1, e->name, 2, e->department, 3, e->jobTitle,
            4, e->type, 5, salary, 6, e->status, 7, color, -1);
    }
    refreshIdHints();
}

static void refreshAttendanceTable(void)
{
    int i;
    char worked[10], absent[10], overtime[20];

    gtk_list_store_clear(attendanceStore);
    for (i = 0; i < attendanceCount; i++) {
        Attendance *a = &attendances[i];
        int e = findEmployee(a->empId);
        sprintf(worked, "%d", a->daysWorked);
        sprintf(absent, "%d", a->daysAbsent);
        sprintf(overtime, "%.1f", a->overtimeHours);
        gtk_list_store_insert_with_values(attendanceStore, NULL, -1,
            0, a->empId, 1, (e >= 0) ? employees[e].name : "?", 2, a->month,
            3, worked, 4, absent, 5, overtime,
            6, (a->daysAbsent > 3) ? "red" : NULL, -1);
    }
}

static void refreshPayrollTable(void)
{
    int i;
    char gross[30], deductions[30], net[30];

    gtk_list_store_clear(payrollStore);
    for (i = 0; i < payrollCount; i++) {
        Payroll *p = &payrolls[i];
        int e = findEmployee(p->empId);
        money(p->gross, gross);
        money(p->totalDeductions, deductions);
        money(p->net, net);
        gtk_list_store_insert_with_values(payrollStore, NULL, -1,
            0, p->empId, 1, (e >= 0) ? employees[e].name : "?", 2, p->month,
            3, gross, 4, deductions, 5, net, 6, NULL, -1);
    }
}

static void refreshHistoryTable(void)
{
    int i;
    char filterType[30], filterText[30];

    getComboText(historyFilterCombo, filterType, sizeof(filterType));
    getEntryText(historyFilterEntry, filterText, sizeof(filterText));

    gtk_list_store_clear(historyStore);
    for (i = 0; i < historyCount; i++) {
        History *h = &history[i];

        if (filterText[0] != '\0') {
            if (strcmp(filterType, "Employee ID") == 0 && strcmp(h->empId, filterText) != 0) continue;
            if (strcmp(filterType, "Pay Month") == 0 && strcmp(h->month, filterText) != 0) continue;
        }
        gtk_list_store_insert_with_values(historyStore, NULL, -1,
            0, h->dateTime, 1, h->empId, 2, h->month, 3, h->action, 4, NULL, -1);
    }
}

/* ================================================================
 *  REFRESHING THE DASHBOARD
 * ================================================================ */

/* 1234567.0 -> "1,234,567" */
static void formatThousands(double value, char *out)
{
    char digits[40];
    int i, n, j = 0;

    snprintf(digits, sizeof(digits), "%.0f", value);
    n = (int)strlen(digits);
    for (i = 0; i < n; i++) {
        if (i > 0 && (n - i) % 3 == 0 && digits[i - 1] != '-') out[j++] = ',';
        out[j++] = digits[i];
    }
    out[j] = '\0';
}

/* "03-2026" -> "02-2026", "01-2026" -> "12-2025" */
static void previousMonth(char *month)
{
    int m = 0, y = 0;
    sscanf(month, "%d-%d", &m, &y);
    m--;
    if (m < 1) { m = 12; y--; }
    sprintf(month, "%02d-%04d", m, y);
}

static void setLabelText(GtkWidget *label, const char *text)
{
    gtk_label_set_text(GTK_LABEL(label), text);
}

static void refreshDashboardCombo(void)
{
    int i, old = gtk_combo_box_get_active(GTK_COMBO_BOX(dashEmployeeCombo));
    char text[100];

    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(dashEmployeeCombo));
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].status, "Terminated") == 0) continue;
        snprintf(text, sizeof(text), "%s - %s", employees[i].id, employees[i].name);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dashEmployeeCombo), text);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(dashEmployeeCombo), old >= 0 ? old : 0);
    if (gtk_combo_box_get_active(GTK_COMBO_BOX(dashEmployeeCombo)) == -1) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(dashEmployeeCombo), 0);
    }
}

static void refreshDashboardTable(void)
{
    int i, shown = 0;
    char *filter = g_utf8_strdown(gtk_entry_get_text(GTK_ENTRY(dashSearchEntry)), -1);

    gtk_list_store_clear(dashRecentStore);
    for (i = attendanceCount - 1; i >= 0 && shown < 5; i--) {      /* newest first */
        Attendance *a = &attendances[i];
        int e = findEmployee(a->empId);
        const char *name = (e >= 0) ? employees[e].name : "?";
        char number[20], worked[10], absent[10], overtime[20];

        if (filter[0] != '\0') {
            char *id = g_utf8_strdown(a->empId, -1), *nm = g_utf8_strdown(name, -1);
            int match = (strstr(id, filter) != NULL || strstr(nm, filter) != NULL);
            g_free(id);
            g_free(nm);
            if (!match) continue;
        }
        shown++;
        sprintf(number, "%d", shown);
        sprintf(worked, "%d", a->daysWorked);
        sprintf(absent, "%d", a->daysAbsent);
        sprintf(overtime, "%.1f", a->overtimeHours);
        gtk_list_store_insert_with_values(dashRecentStore, NULL, -1,
            0, number, 1, a->empId, 2, name, 3, a->month, 4, worked, 5, absent, 6, overtime,
            7, (a->daysAbsent > 3) ? "Absent" : "Present",
            8, (a->daysAbsent > 3) ? "#dc2626" : "#16a34a", -1);
    }
    g_free(filter);
}

static void refreshDashboard(void)
{
    int i, m, active = 0, recorded = 0, absentDays = 0, payslips = 0;
    double payrollTotal = 0, totalWorked = 0, totalAbsent = 0;
    char month[10], text[100], number[40];

    if (dashMonth[0] == 0) getCurrentMonth(dashMonth);
    strcpy(month, dashMonth);
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].status, "Terminated") != 0) active++;
    }
    for (i = 0; i < attendanceCount; i++) {
        if (strcmp(attendances[i].month, month) == 0) {
            recorded++;
            absentDays += attendances[i].daysAbsent;
        }
    }
    for (i = 0; i < payrollCount; i++) {
        if (strcmp(payrolls[i].month, month) == 0) {
            payrollTotal += payrolls[i].net;
            payslips++;
        }
    }

    sprintf(text, "%d", active);
    setLabelText(dashTotalValue, text);
    sprintf(text, "%d registered", employeeCount);
    setLabelText(dashTotalSub, text);
    sprintf(text, "%d", recorded);
    setLabelText(dashRecordedValue, text);
    sprintf(text, "of %d active staff", active);
    setLabelText(dashRecordedSub, text);
    sprintf(text, "%d", absentDays);
    setLabelText(dashAbsentValue, text);
    sprintf(text, "days in %s", month);
    setLabelText(dashAbsentSub, text);
    if (payrollTotal >= 1000000) sprintf(number, "%.2fM", payrollTotal / 1000000);
    else formatThousands(payrollTotal, number);
    sprintf(text, "%s %s", CURRENCY, number);
    setLabelText(dashPayrollValue, text);
    sprintf(text, "%d payslip(s) done", payslips);
    setLabelText(dashPayrollSub, text);

    /* chart data: the last CHART_MONTHS months, oldest on the left */
    strcpy(text, month);
    for (m = CHART_MONTHS - 1; m >= 0; m--) {
        double w = 0, a = 0;
        int n = 0;
        strcpy(chartLabels[m], text);
        for (i = 0; i < attendanceCount; i++) {
            if (strcmp(attendances[i].month, text) != 0) continue;
            w += attendances[i].daysWorked;
            a += attendances[i].daysAbsent;
            n++;
        }
        chartRecords[m] = n;
        chartWorked[m]  = n ? w / n : 0;
        chartAbsent[m]  = n ? a / n : 0;
        chartRate[m]    = (w + a > 0) ? w / (w + a) : 0;
        totalWorked += w;
        totalAbsent += a;
        previousMonth(text);
    }
    sprintf(text, "%.1f%%", (totalWorked + totalAbsent > 0) ? 100.0 * totalWorked / (totalWorked + totalAbsent) : 0.0);
    setLabelText(dashRateLabel, text);
    gtk_widget_queue_draw(dashChartArea);

    refreshDashboardCombo();
    refreshDashboardTable();
}

/* Draws the "Attendance Overview" chart (average days per employee, per month) */
static gboolean onDrawChart(GtkWidget *area, cairo_t *cr, gpointer data)
{
    int i;
    double W = gtk_widget_get_allocated_width(area), H = gtk_widget_get_allocated_height(area);
    double left = 34, top = 12, bottom = 50, pw = W - left - 10, ph = H - top - bottom;
    double slot = pw / CHART_MONTHS, barW = slot * 0.26, axisMax = 25;
    cairo_text_extents_t ext;
    char text[20];

    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 11);
    cairo_set_line_width(cr, 1);

    for (i = 0; i <= 5; i++) {                               /* grid + y axis */
        double y = top + ph - ph * (i * 5) / axisMax;
        cairo_set_source_rgb(cr, 0.90, 0.91, 0.95);
        cairo_move_to(cr, left, y + 0.5);
        cairo_line_to(cr, W - 10, y + 0.5);
        cairo_stroke(cr);
        sprintf(text, "%d", i * 5);
        cairo_text_extents(cr, text, &ext);
        cairo_set_source_rgb(cr, 0.4, 0.42, 0.5);
        cairo_move_to(cr, left - 8 - ext.width, y + 4);
        cairo_show_text(cr, text);
    }
    for (i = 0; i < CHART_MONTHS; i++) {                     /* bars + labels */
        double cx = left + slot * (i + 0.5);
        double hw = ph * chartWorked[i] / axisMax, ha = ph * chartAbsent[i] / axisMax;
        cairo_set_source_rgb(cr, 0.31, 0.27, 0.90);
        cairo_rectangle(cr, cx - barW, top + ph - hw, barW, hw);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 0.78, 0.76, 0.98);
        cairo_rectangle(cr, cx, top + ph - ha, barW, ha);
        cairo_fill(cr);
        cairo_text_extents(cr, chartLabels[i], &ext);
        cairo_set_source_rgb(cr, 0.4, 0.42, 0.5);
        cairo_move_to(cr, cx - ext.width / 2, top + ph + 18);
        cairo_show_text(cr, chartLabels[i]);
    }
    cairo_set_source_rgb(cr, 0.31, 0.27, 0.90);              /* attendance-rate line */
    cairo_set_line_width(cr, 2);
    {
        int started = 0;
        for (i = 0; i < CHART_MONTHS; i++) {
            double x = left + slot * (i + 0.5), y = top + ph - ph * chartRate[i] * WORKING_DAYS / axisMax;
            if (!chartRecords[i]) continue;
            if (!started) { cairo_move_to(cr, x, y); started = 1; } else cairo_line_to(cr, x, y);
        }
        cairo_stroke(cr);
    }
    for (i = 0; i < CHART_MONTHS; i++) {
        double x = left + slot * (i + 0.5), y = top + ph - ph * chartRate[i] * WORKING_DAYS / axisMax;
        if (!chartRecords[i]) continue;
        cairo_arc(cr, x, y, 4, 0, 6.2832);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.31, 0.27, 0.90);
        cairo_stroke(cr);
    }
    {                                                        /* legend */
        static const char *names[3] = {"Present", "Absent", "Attendance Rate"};
        static const double colors[3][3] = {{0.31, 0.27, 0.90}, {0.78, 0.76, 0.98}, {0.31, 0.27, 0.90}};
        double x = W / 2 - 150, y = H - 10;
        for (i = 0; i < 3; i++) {
            cairo_set_source_rgb(cr, colors[i][0], colors[i][1], colors[i][2]);
            cairo_rectangle(cr, x, y - 9, 12, 10);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, 0.3, 0.32, 0.4);
            cairo_move_to(cr, x + 17, y);
            cairo_show_text(cr, names[i]);
            cairo_text_extents(cr, names[i], &ext);
            x += 17 + ext.x_advance + 18;
        }
    }
    return FALSE;
}

/* Called after every change: save the files and update all the tables */
static void saveAndRefresh(void)
{
    saveAllData();
    refreshDashboard();
    refreshEmployeeTable();
    refreshAttendanceTable();
    refreshPayrollTable();
    refreshHistoryTable();
}

/* Returns the index of the employee selected in the table, or -1 */
static int getSelectedEmployee(void)
{
    GtkTreeSelection *selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(employeeTree));
    GtkTreeModel *model;
    GtkTreeIter iter;
    gchar *id;
    int index;

    if (!gtk_tree_selection_get_selected(selection, &model, &iter)) {
        return -1;
    }
    gtk_tree_model_get(model, &iter, 0, &id, -1);
    index = findEmployee(id);
    g_free(id);
    return index;
}

/* ================================================================
 *  1. EMPLOYEES TAB
 * ================================================================ */

/* ---- Register a new employee ---- */
static void onAddEmployee(GtkWidget *button, gpointer data)
{
    char today[12], newId[20];
    GtkWidget *grid = createGrid();
    GtkWidget *idEntry, *nameEntry, *nationalEntry, *deptCombo, *jobEntry, *typeCombo;
    GtkWidget *dateEntry, *bankEntry, *salaryEntry, *transportEntry, *medicalEntry;
    GtkWidget *dialog;

    if (employeeCount >= MAX_EMPLOYEES) {
        showError("The maximum number of employees has been reached.");
        return;
    }

    getToday(today);
    generateEmployeeId(newId);     /* suggested ID, the user may change it */
    idEntry        = addEntryRow(grid, 0, "Employee ID:", newId);
    nameEntry      = addEntryRow(grid, 1, "Full name:", "");
    nationalEntry  = addEntryRow(grid, 2, "National ID:", "");
    deptCombo      = addComboRow(grid, 3, "Department:", DEPARTMENTS, NUM_DEPARTMENTS, "");
    jobEntry       = addEntryRow(grid, 4, "Job title:", "");
    typeCombo      = addComboRow(grid, 5, "Employment type:", EMPLOYMENT_TYPES, NUM_TYPES, "");
    dateEntry      = addEntryRow(grid, 6, "Date of joining (YYYY-MM-DD):", today);
    bankEntry      = addEntryRow(grid, 7, "Bank account number:", "");
    salaryEntry    = addEntryRow(grid, 8, "Basic salary:", "");
    transportEntry = addEntryRow(grid, 9, "Transport allowance:", "0");
    medicalEntry   = addEntryRow(grid, 10, "Medical allowance:", "0");

    dialog = createFormDialog("Add Employee", grid, "_Save");

    /* We keep the dialog open until the data is valid or the user cancels */
    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK) {
        Employee e;
        char text[50], message[200];

        memset(&e, 0, sizeof(e));
        getEntryText(idEntry,       e.id,          sizeof(e.id));
        getEntryText(nameEntry,     e.name,        sizeof(e.name));
        getEntryText(nationalEntry, e.nationalId,  sizeof(e.nationalId));
        getComboText(deptCombo,     e.department,  sizeof(e.department));
        getEntryText(jobEntry,      e.jobTitle,    sizeof(e.jobTitle));
        getComboText(typeCombo,     e.type,        sizeof(e.type));
        getEntryText(dateEntry,     e.joinDate,    sizeof(e.joinDate));
        getEntryText(bankEntry,     e.bankAccount, sizeof(e.bankAccount));
        strcpy(e.status, "Active");

        /* ---------- validation ---------- */
        if (e.id[0] == '\0')                      { showError("Employee ID cannot be empty."); continue; }
        if (findEmployee(e.id) != -1)             { showError("This Employee ID already exists."); continue; }
        if (e.name[0] == '\0')                    { showError("Name cannot be empty."); continue; }
        if (e.nationalId[0] == '\0')              { showError("National ID cannot be empty."); continue; }
        if (findEmployeeByNationalId(e.nationalId) != -1) {
            showError("This National ID already belongs to another employee.");
            continue;
        }
        if (e.jobTitle[0] == '\0')                { showError("Job title cannot be empty."); continue; }
        if (!isValidDate(e.joinDate))             { showError("Date of joining must be a valid date (YYYY-MM-DD)."); continue; }
        if (isFutureDate(e.joinDate))             { showError("Date of joining cannot be in the future."); continue; }
        if (e.bankAccount[0] == '\0')             { showError("Bank account number cannot be empty."); continue; }

        getEntryText(salaryEntry, text, sizeof(text));
        if (!textToDouble(text, &e.basicSalary) || e.basicSalary <= 0) {
            showError("Basic salary must be a number greater than 0.");
            continue;
        }
        getEntryText(transportEntry, text, sizeof(text));
        if (!textToDouble(text, &e.transport) || e.transport < 0) {
            showError("Transport allowance must be a number >= 0.");
            continue;
        }
        getEntryText(medicalEntry, text, sizeof(text));
        if (!textToDouble(text, &e.medical) || e.medical < 0) {
            showError("Medical allowance must be a number >= 0.");
            continue;
        }

        /* ---------- everything is OK: save ---------- */
        employees[employeeCount] = e;
        employeeCount++;

        sprintf(message, "Registered employee %s (%s, %s)", e.name, e.department, e.type);
        addHistory(e.id, "", message);
        saveAndRefresh();

        sprintf(message, "Employee \"%s\" was saved successfully.", e.name);
        showNotification("Employee registered", message);
        showInfo(message);
        break;
    }
    gtk_widget_destroy(dialog);
}

/* ---- Update the selected employee ---- */
static void onUpdateEmployee(GtkWidget *button, gpointer data)
{
    int index = getSelectedEmployee();
    Employee *e;
    GtkWidget *grid, *deptCombo, *jobEntry, *typeCombo, *salaryEntry, *statusCombo, *dialog;
    char salaryText[30];

    if (index == -1) {
        showError("Please select an employee in the table first.");
        return;
    }
    e = &employees[index];

    grid = createGrid();
    money(e->basicSalary, salaryText);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(e->name), 0, 0, 2, 1);
    deptCombo   = addComboRow(grid, 1, "Department:", DEPARTMENTS, NUM_DEPARTMENTS, e->department);
    jobEntry    = addEntryRow(grid, 2, "Job title:", e->jobTitle);
    typeCombo   = addComboRow(grid, 3, "Employment type:", EMPLOYMENT_TYPES, NUM_TYPES, e->type);
    salaryEntry = addEntryRow(grid, 4, "Basic salary:", salaryText);
    statusCombo = addComboRow(grid, 5, "Status:", STATUSES, NUM_STATUS, e->status);

    dialog = createFormDialog("Update Employee", grid, "_Save");

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK) {
        char jobTitle[40], newStatus[20], message[200];
        double newSalary;

        getEntryText(jobEntry, jobTitle, sizeof(jobTitle));
        getEntryText(salaryEntry, salaryText, sizeof(salaryText));
        getComboText(statusCombo, newStatus, sizeof(newStatus));

        if (jobTitle[0] == '\0') { showError("Job title cannot be empty."); continue; }
        if (!textToDouble(salaryText, &newSalary) || newSalary <= 0) {
            showError("Basic salary must be a number greater than 0.");
            continue;
        }

        /* A salary change must be written in the history */
        if (newSalary != e->basicSalary) {
            sprintf(message, "Basic salary changed from %.2f to %.2f", e->basicSalary, newSalary);
            addHistory(e->id, "", message);
            e->basicSalary = newSalary;
        }
        if (strcmp(newStatus, e->status) != 0) {
            sprintf(message, "Status changed from %s to %s", e->status, newStatus);
            addHistory(e->id, "", message);
            strcpy(e->status, newStatus);
        }
        getComboText(deptCombo, e->department, sizeof(e->department));
        getComboText(typeCombo, e->type, sizeof(e->type));
        strcpy(e->jobTitle, jobTitle);

        sprintf(message, "Updated employee: %s, %s, %s", e->department, e->jobTitle, e->type);
        addHistory(e->id, "", message);
        saveAndRefresh();
        showInfo("Employee updated successfully.");
        break;
    }
    gtk_widget_destroy(dialog);
}

/* ---- Remove (terminate) an employee ---- */
static void onRemoveEmployee(GtkWidget *button, gpointer data)
{
    int selected = getSelectedEmployee();
    GtkWidget *grid = createGrid();
    GtkWidget *idEntry, *dialog;

    idEntry = addEntryRow(grid, 0, "Employee ID to remove:",
                          (selected >= 0) ? employees[selected].id : "");
    dialog = createFormDialog("Remove Employee", grid, "_Remove");

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK) {
        char id[20], message[200];
        int index;

        getEntryText(idEntry, id, sizeof(id));
        index = findEmployee(id);
        if (index == -1) { showError("No employee has this ID."); continue; }
        if (strcmp(employees[index].status, "Terminated") == 0) {
            showError("This employee is already terminated.");
            continue;
        }

        sprintf(message, "Do you really want to terminate %s (%s)?\nTheir records will be kept.",
                employees[index].name, id);
        if (askConfirmation(message)) {
            strcpy(employees[index].status, "Terminated");
            addHistory(id, "", "Employee terminated");
            saveAndRefresh();
            snprintf(message, sizeof(message), "%s (%s) was marked as Terminated.",
                     employees[index].name, id);
            showNotification("Employee terminated", message);
            showInfo("The employee was marked as Terminated.");
        }
        break;
    }
    gtk_widget_destroy(dialog);
}

/* ---- Edit transport and medical allowances of the selected employee ---- */
static void onEditAllowances(GtkWidget *button, gpointer data)
{
    int index = getSelectedEmployee();
    Employee *e;
    GtkWidget *grid, *transportEntry, *medicalEntry, *dialog;
    char transportText[30], medicalText[30];

    if (index == -1) {
        showError("Please select an employee in the table first.");
        return;
    }
    e = &employees[index];

    grid = createGrid();
    money(e->transport, transportText);
    money(e->medical, medicalText);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(e->name), 0, 0, 2, 1);
    transportEntry = addEntryRow(grid, 1, "Transport allowance:", transportText);
    medicalEntry   = addEntryRow(grid, 2, "Medical allowance:", medicalText);
    gtk_grid_attach(GTK_GRID(grid),
        gtk_label_new("Housing (15% of basic) is automatic.\nThe bonus % is entered when calculating salary."),
        0, 3, 2, 1);

    dialog = createFormDialog("Edit Allowances", grid, "_Save");

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_OK) {
        double transport, medical;
        char message[200];

        getEntryText(transportEntry, transportText, sizeof(transportText));
        getEntryText(medicalEntry, medicalText, sizeof(medicalText));

        if (!textToDouble(transportText, &transport) || transport < 0) {
            showError("Transport allowance must be a number >= 0.");
            continue;
        }
        if (!textToDouble(medicalText, &medical) || medical < 0) {
            showError("Medical allowance must be a number >= 0.");
            continue;
        }
        e->transport = transport;
        e->medical = medical;

        sprintf(message, "Allowances updated: transport %.2f, medical %.2f", transport, medical);
        addHistory(e->id, "", message);
        saveAndRefresh();
        showInfo("Allowances updated successfully.");
        break;
    }
    gtk_widget_destroy(dialog);
}

/* When the user clicks an employee in the table, copy the ID
   into the forms of the other tabs (so it doesn't need to be typed) */
static void onEmployeeSelected(GtkTreeSelection *selection, gpointer data)
{
    int index = getSelectedEmployee();
    if (index == -1) return;

    gtk_entry_set_text(GTK_ENTRY(attIdEntry),  employees[index].id);
    gtk_entry_set_text(GTK_ENTRY(salIdEntry),  employees[index].id);
    gtk_entry_set_text(GTK_ENTRY(slipIdEntry), employees[index].id);
}

static void onShowTerminatedToggled(GtkWidget *check, gpointer data)
{
    refreshEmployeeTable();
}

static GtkWidget *createEmployeesTab(void)
{
    const char *titles[] = {"Employee ID", "Full Name", "Department", "Job Title", "Type", "Basic Salary", "Status"};
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *legend;
    char legendText[300];

    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    gtk_box_pack_start(GTK_BOX(buttons), createButton("Add Employee", G_CALLBACK(onAddEmployee)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), createButton("Update Selected", G_CALLBACK(onUpdateEmployee)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), createButton("Edit Allowances", G_CALLBACK(onEditAllowances)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), createButton("Remove Employee", G_CALLBACK(onRemoveEmployee)), FALSE, FALSE, 0);

    showTerminatedCheck = gtk_check_button_new_with_label("Show terminated employees");
    g_signal_connect(showTerminatedCheck, "toggled", G_CALLBACK(onShowTerminatedToggled), NULL);
    gtk_box_pack_end(GTK_BOX(buttons), showTerminatedCheck, FALSE, FALSE, 0);

    employeeTree = createTable(titles, 7, &employeeStore);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(employeeTree)), "changed",
                     G_CALLBACK(onEmployeeSelected), NULL);

    legend = gtk_label_new(NULL);
    sprintf(legendText,
            "Colours:  <span foreground='grey'>Grey = Terminated (excluded from payroll)</span>   "
            "<span foreground='blue'>Blue = Intern</span>   "
            "<span foreground='red'>Red = salary below minimum wage (%.0f)</span>", MIN_WAGE);
    gtk_label_set_markup(GTK_LABEL(legend), legendText);
    gtk_widget_set_halign(legend, GTK_ALIGN_START);

    gtk_box_pack_start(GTK_BOX(box), buttons, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), makeScrollable(employeeTree), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), legend, FALSE, FALSE, 0);
    return box;
}

/* ================================================================
 *  2. ATTENDANCE TAB
 * ================================================================ */
static void onSaveAttendance(GtkWidget *button, gpointer data)
{
    Attendance a;
    char text[30], message[200];
    int index, existing;

    memset(&a, 0, sizeof(a));
    getEntryText(attIdEntry, a.empId, sizeof(a.empId));
    getEntryText(attMonthEntry, a.month, sizeof(a.month));

    index = findEmployee(a.empId);
    if (index == -1) { showError("No employee has this ID."); return; }
    if (strcmp(employees[index].status, "Terminated") == 0) {
        showError("This employee is terminated and excluded from payroll.");
        return;
    }
    if (!isValidMonth(a.month)) { showError("Pay month must be written as MM-YYYY (example: 03-2026)."); return; }

    getEntryText(attWorkedEntry, text, sizeof(text));
    if (!textToInt(text, &a.daysWorked) || a.daysWorked < 0) {
        showError("Days worked must be a whole number >= 0.");
        return;
    }
    getEntryText(attAbsentEntry, text, sizeof(text));
    if (!textToInt(text, &a.daysAbsent) || a.daysAbsent < 0) {
        showError("Days absent must be a whole number >= 0.");
        return;
    }
    if (a.daysWorked + a.daysAbsent > WORKING_DAYS) {
        sprintf(message, "Days worked + days absent cannot be more than %d.", WORKING_DAYS);
        showError(message);
        return;
    }
    getEntryText(attOvertimeEntry, text, sizeof(text));
    if (!textToDouble(text, &a.overtimeHours) || a.overtimeHours < 0 || a.overtimeHours > MAX_OVERTIME) {
        sprintf(message, "Overtime hours must be between 0 and %d.", MAX_OVERTIME);
        showError(message);
        return;
    }
    if (findPayroll(a.empId, a.month) != -1) {
        showError("The salary for this month is already calculated. Attendance cannot be changed.");
        return;
    }

    /* Update the record if it exists, otherwise add a new one */
    existing = findAttendance(a.empId, a.month);
    if (existing != -1) {
        attendances[existing] = a;
    } else {
        if (attendanceCount >= MAX_ATTENDANCE) { showError("Attendance list is full."); return; }
        attendances[attendanceCount] = a;
        attendanceCount++;
    }

    sprintf(message, "Attendance recorded: %d worked, %d absent, %.1f overtime hours",
            a.daysWorked, a.daysAbsent, a.overtimeHours);
    addHistory(a.empId, a.month, message);
    saveAndRefresh();
    showInfo("Attendance saved successfully.");
}

/* Opens/closes a floating form (the dark backdrop is shown with it) */
static void onToggleForm(GtkWidget *button, gpointer revealer)
{
    gboolean open = !gtk_revealer_get_reveal_child(GTK_REVEALER(revealer));
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), open);
    gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(revealer), "backdrop")), open);
    gtk_button_set_label(GTK_BUTTON(button),
                         open ? "Close Form" : (const char *)g_object_get_data(G_OBJECT(button), "label"));
}

static gboolean onBackdropClicked(GtkWidget *backdrop, GdkEvent *event, gpointer toggle)
{
    gtk_button_clicked(GTK_BUTTON(toggle));      /* clicking outside the form closes it */
    return TRUE;
}

/* A small "+ Add" button above the table; the form floats IN FRONT of the table (overlay) */
static GtkWidget *createFormOverlay(const char *label, GtkWidget *form, GtkWidget *below, int width)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *overlay = gtk_overlay_new();
    GtkWidget *revealer = gtk_revealer_new();
    GtkWidget *backdrop = gtk_event_box_new();
    GtkWidget *popup = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *button = gtk_button_new_with_label(label);
    GtkWidget *close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    GtkWidget *title = gtk_label_new(label[0] == '+' ? label + 2 : label);

    /* header strip: title + X button */
    gtk_style_context_add_class(gtk_widget_get_style_context(head), "form-popup-head");
    gtk_style_context_add_class(gtk_widget_get_style_context(title), "form-popup-title");
    gtk_style_context_add_class(gtk_widget_get_style_context(close), "form-popup-close");
    gtk_widget_set_tooltip_text(close, "Close");
    gtk_box_pack_start(GTK_BOX(head), title, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(head), close, FALSE, FALSE, 0);

    gtk_container_set_border_width(GTK_CONTAINER(body), 12);
    gtk_box_pack_start(GTK_BOX(body), form, FALSE, FALSE, 0);

    gtk_style_context_add_class(gtk_widget_get_style_context(popup), "form-popup");
    gtk_widget_set_size_request(popup, width, -1);
    gtk_box_pack_start(GTK_BOX(popup), head, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(popup), body, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(revealer), popup);
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_widget_set_halign(revealer, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(revealer, GTK_ALIGN_START);
    gtk_widget_set_margin_top(revealer, 12);
    gtk_widget_set_margin_bottom(revealer, 12);

    /* dark see-through layer between the table and the form */
    gtk_style_context_add_class(gtk_widget_get_style_context(backdrop), "form-backdrop");
    gtk_widget_set_no_show_all(backdrop, TRUE);
    g_object_set_data(G_OBJECT(revealer), "backdrop", backdrop);

    gtk_container_add(GTK_CONTAINER(overlay), below);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), backdrop);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), revealer);   /* drawn on top of everything */
    gtk_widget_set_vexpand(overlay, TRUE);

    g_object_set_data(G_OBJECT(button), "label", (gpointer)label);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), "add-button");
    gtk_widget_set_halign(button, GTK_ALIGN_START);
    g_signal_connect(button, "clicked", G_CALLBACK(onToggleForm), revealer);
    g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_button_clicked), button);
    g_signal_connect(backdrop, "button-press-event", G_CALLBACK(onBackdropClicked), button);

    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), overlay, TRUE, TRUE, 0);
    return box;
}

static GtkWidget *createAttendanceTab(void)
{
    const char *titles[] = {"Employee ID", "Name", "Month", "Days Worked", "Days Absent", "Overtime Hours"};
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *grid = createGrid();
    GtkWidget *tree, *below = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8), *note;
    char month[10];

    getCurrentMonth(month);
    attIdEntry       = addEntryRow(grid, 0, "Employee ID:", "");
    addIdHints(attIdEntry);
    attMonthEntry    = addEntryRow(grid, 1, "Pay month (MM-YYYY):", month);
    attWorkedEntry   = addEntryRow(grid, 2, "Days worked:", "");
    attAbsentEntry   = addEntryRow(grid, 3, "Days absent:", "0");
    attOvertimeEntry = addEntryRow(grid, 4, "Overtime hours (0-60):", "0");
    gtk_grid_attach(GTK_GRID(grid), createButton("Save Attendance", G_CALLBACK(onSaveAttendance)), 1, 5, 1, 1);

    tree = createTable(titles, 6, &attendanceStore);

    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    note = gtk_label_new("Rows in red: more than 3 days absent");
    gtk_widget_set_halign(note, GTK_ALIGN_END);
    gtk_box_pack_start(GTK_BOX(below), note, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(below), makeScrollable(tree), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), createFormOverlay("+ Add Attendance", grid, below, 560), TRUE, TRUE, 0);
    return box;
}

/* ================================================================
 *  3. SALARY & DEDUCTIONS TAB
 * ================================================================ */

/* Shows the deductions of a payroll record in the deductions table */
static void fillDeductionTable(const Payroll *p, const char *title)
{
    char amount[30];

    gtk_label_set_text(GTK_LABEL(deductionLabel), title);
    gtk_list_store_clear(deductionStore);

    money(p->incomeTax, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "Income tax (progressive)", 1, amount, 2, NULL, -1);
    money(p->socialSecurity, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "Social security (3% of basic)", 1, amount, 2, NULL, -1);
    money(p->absenceDeduction, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "Absence deduction", 1, amount, 2, NULL, -1);
    money(p->loan, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "Loan repayment", 1, amount, 2, NULL, -1);
    money(p->totalDeductions, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "TOTAL DEDUCTIONS", 1, amount, 2, "red", -1);
    money(p->gross, amount);
    gtk_list_store_insert_with_values(deductionStore, NULL, -1, 0, "Gross salary", 1, amount, 2, "blue", -1);
}

/*
 * Reads the salary form, checks it and calculates the payroll into 'p'.
 * Returns 1 if everything is valid, 0 if an error was shown.
 */
static int prepareSalary(Payroll *p)
{
    char id[20], month[10], text[30];
    double bonusPercent = 0, loan = 0;
    int e, a;

    getEntryText(salIdEntry, id, sizeof(id));
    getEntryText(salMonthEntry, month, sizeof(month));

    e = findEmployee(id);
    if (e == -1) { showError("No employee has this ID."); return 0; }
    if (strcmp(employees[e].status, "Terminated") == 0) {
        showError("This employee is terminated and excluded from payroll.");
        return 0;
    }
    if (!isValidMonth(month)) { showError("Pay month must be written as MM-YYYY."); return 0; }

    getEntryText(salBonusEntry, text, sizeof(text));
    if (text[0] != '\0' && (!textToDouble(text, &bonusPercent) || bonusPercent < 0 || bonusPercent > 20)) {
        showError("Performance bonus must be between 0 and 20 percent.");
        return 0;
    }
    getEntryText(salLoanEntry, text, sizeof(text));
    if (text[0] != '\0' && (!textToDouble(text, &loan) || loan < 0)) {
        showError("Loan repayment must be a number >= 0.");
        return 0;
    }

    a = findAttendance(id, month);
    if (a == -1) {
        showError("No attendance recorded for this employee and month.\nPlease record attendance first.");
        return 0;
    }

    calculatePayroll(&employees[e], &attendances[a], bonusPercent, loan, p);
    return 1;
}

static void onCalculateSalary(GtkWidget *button, gpointer data)
{
    Payroll p;
    char message[1000], text[100];
    GtkWidget *dialog;

    if (!prepareSalary(&p)) return;

    if (findPayroll(p.empId, p.month) != -1) {
        sprintf(message, "Employee %s has already been paid for %s.\nAn employee cannot be paid twice for the same month.",
                p.empId, p.month);
        showError(message);
        return;
    }
    fillDeductionTable(&p, "Deductions (calculated)");

    if (p.totalDeductions > p.gross) {
        sprintf(message, "Total deductions (%.2f) are bigger than the gross salary (%.2f).\nThe payroll record was NOT saved.",
                p.totalDeductions, p.gross);
        showError(message);
        return;
    }
    if (payrollCount >= MAX_PAYROLL) { showError("Payroll list is full."); return; }

    /* Save the payroll record */
    payrolls[payrollCount] = p;
    payrollCount++;
    sprintf(text, "Salary calculated: gross %.2f, net %.2f", p.gross, p.net);
    addHistory(p.empId, p.month, text);
    saveAndRefresh();
    snprintf(text, sizeof(text), "%s, %s: net salary %.2f %s", p.empId, p.month, p.net, CURRENCY);
    showNotification("Salary calculated", text);

    /* Show the breakdown. %-20s = label padded to 20 characters,
       %14.2f = number right-aligned in 14 characters, so the columns line up. */
    sprintf(message,
            "%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n"
            "%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n\n"
            "%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n%-20s%14.2f\n\n"
            "%-20s%14.2f",
            "Basic salary", p.basicSalary, "Housing (15%)", p.housing,
            "Transport", p.transport, "Medical", p.medical,
            "Performance bonus", p.bonus, "Overtime pay", p.overtimePay,
            "GROSS SALARY", p.gross,
            "Income tax", p.incomeTax, "Social security", p.socialSecurity,
            "Absence deduction", p.absenceDeduction, "Loan repayment", p.loan,
            "TOTAL DEDUCTIONS", p.totalDeductions,
            "NET SALARY", p.net);
    sprintf(text, "Salary of %s for %s (saved)", p.empId, p.month);

    /* A message dialog whose second text uses a fixed-width font (<tt>) */
    dialog = gtk_message_dialog_new(GTK_WINDOW(mainWindow), GTK_DIALOG_MODAL,
                                    GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s", text);
    gtk_message_dialog_format_secondary_markup(GTK_MESSAGE_DIALOG(dialog), "<tt>%s</tt>", message);
    gtk_window_set_title(GTK_WINDOW(dialog), "Salary Breakdown");
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

/* Shows the deductions: the saved record if it exists, otherwise a preview */
static void onShowDeductions(GtkWidget *button, gpointer data)
{
    char id[20], month[10];
    Payroll p;
    int index;

    getEntryText(salIdEntry, id, sizeof(id));
    getEntryText(salMonthEntry, month, sizeof(month));

    index = findPayroll(id, month);
    if (index != -1) {
        fillDeductionTable(&payrolls[index], "Deductions (saved payroll record)");
    } else if (prepareSalary(&p)) {
        fillDeductionTable(&p, "Deductions (preview - not saved yet)");
    }
}

static GtkWidget *createSalaryTab(void)
{
    const char *deductionTitles[] = {"Deduction", "Amount"};
    const char *payrollTitles[] = {"Employee ID", "Name", "Month", "Gross", "Total Deductions", "Net Salary"};
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 15);
    GtkWidget *grid = createGrid();
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *deductionTree, *payrollTree, *label, *below = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    char month[10];

    getCurrentMonth(month);
    salIdEntry    = addEntryRow(grid, 0, "Employee ID:", "");
    addIdHints(salIdEntry);
    salMonthEntry = addEntryRow(grid, 1, "Pay month (MM-YYYY):", month);
    salBonusEntry = addEntryRow(grid, 2, "Performance bonus % (0-20):", "0");
    salLoanEntry  = addEntryRow(grid, 3, "Loan repayment:", "0");
    gtk_box_pack_start(GTK_BOX(buttons), createButton("Calculate Salary", G_CALLBACK(onCalculateSalary)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), createButton("Show Deductions", G_CALLBACK(onShowDeductions)), FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), buttons, 1, 4, 1, 1);

    deductionLabel = gtk_label_new("Deductions");
    deductionTree = createTable(deductionTitles, 2, &deductionStore);
    gtk_box_pack_start(GTK_BOX(right), deductionLabel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), deductionTree, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(top), grid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), right, TRUE, TRUE, 0);

    payrollTree = createTable(payrollTitles, 6, &payrollStore);
    label = gtk_label_new("All payroll records:");
    gtk_widget_set_halign(label, GTK_ALIGN_START);

    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_box_pack_start(GTK_BOX(below), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(below), makeScrollable(payrollTree), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), createFormOverlay("+ Calculate Salary", top, below, 900), TRUE, TRUE, 0);
    return box;
}

/* ================================================================
 *  4 + 6. A POPUP THAT SHOWS TEXT AND CAN EXPORT IT TO A FILE
 *         (used for the payslip and for the report)
 * ================================================================ */
#define RESPONSE_EXPORT 1

/* Returns 1 if the text was exported to the file */
static int showTextPopup(const char *title, const char *text, const char *fileName)
{
    int exported = 0;
    GtkWidget *dialog = gtk_dialog_new_with_buttons(title, GTK_WINDOW(mainWindow), GTK_DIALOG_MODAL,
                                                    "_Export to Text File", RESPONSE_EXPORT,
                                                    "_Close", GTK_RESPONSE_CLOSE, NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *view = gtk_text_view_new();

    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)), text, -1);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
    gtk_container_add(GTK_CONTAINER(content), makeScrollable(view));
    gtk_window_set_default_size(GTK_WINDOW(dialog), 620, 600);
    gtk_widget_show_all(dialog);

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == RESPONSE_EXPORT) {
        /* Let the user choose the folder and the file name (Windows "Save As" window) */
        GtkFileChooserNative *chooser = gtk_file_chooser_native_new("Export to Text File", GTK_WINDOW(dialog),
                                                                    GTK_FILE_CHOOSER_ACTION_SAVE, "_Save", "_Cancel");
        GtkFileFilter *filter = gtk_file_filter_new();
        const char *documents = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);

        gtk_file_filter_set_name(filter, "Text files (*.txt)");
        gtk_file_filter_add_pattern(filter, "*.txt");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(chooser), TRUE);
        if (documents != NULL) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(chooser), documents);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(chooser), fileName);

        if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
            char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
            char *withTxt = g_str_has_suffix(path, ".txt") ? g_strdup(path) : g_strconcat(path, ".txt", NULL);
            char *message;
            GError *error = NULL;

            /* g_file_set_contents also works with folder names that have accents/spaces */
            if (g_file_set_contents(withTxt, text, -1, &error)) {
                message = g_strdup_printf("Saved to file:\n%s", withTxt);
                showNotification("File exported", withTxt);
                showInfo(message);
                g_free(message);
                exported = 1;
            } else {
                message = g_strdup_printf("Could not create the file:\n%s", error->message);
                showError(message);
                g_free(message);
                g_error_free(error);
            }
            g_free(withTxt);
            g_free(path);
        }
        g_object_unref(chooser);
    }
    gtk_widget_destroy(dialog);
    return exported;
}

/* ================================================================
 *  4. PAYSLIP TAB
 * ================================================================ */
static void onGeneratePayslip(GtkWidget *button, gpointer data)
{
    char id[20], month[10], fileName[60], text[4000], title[60];
    int index;

    getEntryText(slipIdEntry, id, sizeof(id));
    getEntryText(slipMonthEntry, month, sizeof(month));

    if (findEmployee(id) == -1) { showError("No employee has this ID."); return; }
    if (!isValidMonth(month))   { showError("Pay month must be written as MM-YYYY."); return; }

    index = findPayroll(id, month);
    if (index == -1) {
        showError("The salary for this employee and month has not been calculated yet.");
        return;
    }

    buildPayslipText(&payrolls[index], text, sizeof(text));
    addHistory(id, month, "Payslip generated");
    saveAndRefresh();

    sprintf(fileName, "payslip_%s_%s.txt", id, month);
    sprintf(title, "Payslip - %s - %s", id, month);
    if (showTextPopup(title, text, fileName)) {
        addHistory(id, month, "Payslip exported to text file");
        saveAndRefresh();
    }
}

static GtkWidget *createPayslipTab(void)
{
    GtkWidget *grid = createGrid();
    GtkWidget *info;
    char month[10];

    getCurrentMonth(month);
    info = gtk_label_new("Enter the employee ID and the pay month, then click \"Generate Payslip\".\n"
                         "The salary must be calculated first (tab \"Salary & Deductions\").");
    gtk_grid_attach(GTK_GRID(grid), info, 0, 0, 2, 1);
    slipIdEntry    = addEntryRow(grid, 1, "Employee ID:", "");
    addIdHints(slipIdEntry);
    slipMonthEntry = addEntryRow(grid, 2, "Pay month (MM-YYYY):", month);
    gtk_grid_attach(GTK_GRID(grid), createButton("Generate Payslip", G_CALLBACK(onGeneratePayslip)), 1, 3, 1, 1);
    gtk_widget_set_halign(grid, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(grid, 30);
    return grid;
}

/* ================================================================
 *  5. HISTORY TAB
 * ================================================================ */
static void onApplyFilter(GtkWidget *button, gpointer data)
{
    refreshHistoryTable();
}

static void onShowAllHistory(GtkWidget *button, gpointer data)
{
    gtk_entry_set_text(GTK_ENTRY(historyFilterEntry), "");
    refreshHistoryTable();
}

static GtkWidget *createHistoryTab(void)
{
    const char *titles[] = {"Date & Time", "Employee ID", "Pay Month", "Operation"};
    const char *filterTypes[] = {"Employee ID", "Pay Month"};
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *filterBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *tree;

    historyFilterCombo = createCombo(filterTypes, 2, "Employee ID");
    historyFilterEntry = gtk_entry_new();
    addIdHints(historyFilterEntry);
    gtk_entry_set_placeholder_text(GTK_ENTRY(historyFilterEntry), "Employee ID/name, or month like 11-2026");

    gtk_box_pack_start(GTK_BOX(filterBox), gtk_label_new("Filter by:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(filterBox), historyFilterCombo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(filterBox), historyFilterEntry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(filterBox), createButton("Apply Filter", G_CALLBACK(onApplyFilter)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(filterBox), createButton("Show All", G_CALLBACK(onShowAllHistory)), FALSE, FALSE, 0);

    tree = createTable(titles, 4, &historyStore);

    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_box_pack_start(GTK_BOX(box), filterBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), makeScrollable(tree), TRUE, TRUE, 0);
    return box;
}

/* ================================================================
 *  6. REPORT TAB
 * ================================================================ */
static void onGenerateReport(GtkWidget *button, gpointer data)
{
    char month[10], fileName[60], title[60];
    static char text[20000];     /* static: too big for the normal stack */

    getEntryText(reportMonthEntry, month, sizeof(month));
    if (!isValidMonth(month)) { showError("Pay month must be written as MM-YYYY."); return; }

    buildReportText(month, text, sizeof(text));
    sprintf(fileName, "report_%s.txt", month);
    sprintf(title, "Payroll Report - %s", month);
    showTextPopup(title, text, fileName);
}

static GtkWidget *createReportTab(void)
{
    GtkWidget *grid = createGrid();
    char month[10];

    getCurrentMonth(month);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Choose a month to see the payroll summary report."), 0, 0, 2, 1);
    reportMonthEntry = addEntryRow(grid, 1, "Pay month (MM-YYYY):", month);
    gtk_grid_attach(GTK_GRID(grid), createButton("Generate Report", G_CALLBACK(onGenerateReport)), 1, 2, 1, 1);
    gtk_widget_set_halign(grid, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(grid, 30);
    return grid;
}

/* ================================================================
 *  DASHBOARD PAGE + SIDEBAR + STYLE
 * ================================================================ */
static const char *navNames[]  = {"Dashboard", "Employees", "Attendance", "Salary & Deductions",
                                  "Payslip", "History", "Report"};
#define NAV_COUNT 7
static GtkWidget *navButtons[NAV_COUNT];

static const char *STYLE_SHEET =
    /* Spacing scale: 4 / 8 / 12 / 16 / 24. Radius: 10 (controls), 16 (cards). */
    "window { background: #f4f5fb; font-family: 'Segoe UI', sans-serif; }"
    /* sidebar */
    ".sidebar { background-image: linear-gradient(to bottom, #1f1c4f, #13113a); padding: 24px 16px 16px 16px; }"
    ".brand-logo { background: #4f46e5; border-radius: 16px; min-width: 48px; min-height: 48px; color: #ffffff; font-size: 22px; }"
    ".brand-title { color: #ffffff; font-size: 16px; font-weight: bold; }"
    ".brand-sub { color: #c7c9ee; font-size: 13px; }"
    ".nav-button { background: transparent; background-image: none; border: none; box-shadow: none; text-shadow: none;"
    "  color: #dfe1ff; border-radius: 12px; padding: 0 16px; min-height: 44px; font-size: 14px; }"
    ".nav-button:hover { background-image: none; background: rgba(255,255,255,0.08); }"
    ".nav-active, .nav-active:hover { background-image: none; background: #5b4cf0; color: #ffffff; font-weight: bold; }"
    ".sidebar-divider { background: rgba(255,255,255,0.14); min-height: 1px; }"
    ".avatar { background: #4f46e5; border-radius: 18px; min-width: 36px; min-height: 36px; color: #ffffff; font-weight: bold; font-size: 13px; }"
    ".user-name { color: #ffffff; font-weight: bold; font-size: 13px; }"
    ".user-role { color: #aeb1dd; font-size: 12px; }"
    /* page header */
    ".header-icon { background: #ecebff; color: #4f46e5; border-radius: 12px; padding: 12px; }"
    ".form-popup { background: #ffffff; border: 2px solid #5b4cf0; border-radius: 16px; box-shadow: 0 16px 48px rgba(20,20,58,0.40); }"
    ".form-popup-head { background: #f1efff; border-bottom: 1px solid #d9d5ff; border-radius: 14px 14px 0 0; padding: 12px 16px 12px 20px; }"
    ".form-popup-title { color: #14143a; font-size: 17px; font-weight: bold; }"
    ".form-popup-close { background: transparent; background-image: none; border: none; box-shadow: none; border-radius: 8px; padding: 4px; color: #4f46e5; }"
    ".form-popup-close:hover { background: #e2deff; }"
    ".form-backdrop { background: rgba(20,20,58,0.30); border-radius: 10px; }"
    ".form-popup grid > button, .form-popup grid > box > button { background-image: linear-gradient(to right, #5b4cf0, #4a3ee0); color: #ffffff;"
    "  text-shadow: none; box-shadow: none; border: none; border-radius: 10px; min-height: 36px; font-weight: bold; }"
    ".form-popup grid > button:hover, .form-popup grid > box > button:hover { background-image: linear-gradient(to right, #6a5cf5, #5648e8); }"
    ".page-title { color: #14143a; font-size: 28px; font-weight: bold; }"
    ".page-sub { color: #55597a; font-size: 14px; }"
    ".date-chip:hover { background: #f3f2ff; border-color: #5b4cf0; }"
    ".add-button { background-image: linear-gradient(to right, #5b4cf0, #4a3ee0); color: #ffffff; text-shadow: none; box-shadow: none;"
    "  border: none; border-radius: 8px; padding: 4px 14px; font-weight: bold; }"
    ".add-button:hover { background-image: linear-gradient(to right, #6a5cf5, #5648e8); }"
    ".date-chip { background-image: none; box-shadow: none; text-shadow: none; background: #ffffff; border: 1px solid #dfe1ee; border-radius: 10px; padding: 0 16px; min-height: 40px; color: #14143a; font-size: 14px; }"
    /* cards */
    ".card { background: #ffffff; border-radius: 16px; border: 1px solid #e8e9f4; padding: 20px;"
    "  box-shadow: 0 2px 10px rgba(30,27,75,0.06); }"
    ".stat-blue   { background: #e6eeff; border-color: #d6e1ff; }"
    ".stat-green  { background: #e0f6e8; border-color: #cfeeda; }"
    ".stat-orange { background: #ffece0; border-color: #fddfc9; }"
    ".stat-purple { background: #eee8ff; border-color: #ded5ff; }"
    ".stat-icon { border-radius: 24px; min-width: 48px; min-height: 48px; color: #4f46e5; }"
    ".stat-icon-blue { background: #cfdcff; } .stat-icon-green { background: #c3ecd2; }"
    ".stat-icon-orange { background: #fed7ba; } .stat-icon-purple { background: #d9cdff; }"
    ".stat-title { color: #2b2d4a; font-size: 14px; }"
    ".stat-value { color: #14143a; font-size: 28px; font-weight: bold; }"
    ".stat-sub { color: #5b5f7a; font-size: 12px; }"
    ".card-title { color: #14143a; font-size: 18px; font-weight: bold; }"
    ".field-label { color: #2b2d4a; font-size: 13px; font-weight: 500; }"
    ".required { color: #dc2626; }"
    /* form controls: one height (40px), one radius, one border */
    "entry, combobox button.combo, combobox button { background: #ffffff; background-image: none; border: 1px solid #dcdff0;"
    "  border-radius: 10px; box-shadow: none; padding: 0 12px; min-height: 40px; color: #14143a; }"
    "entry:focus, combobox button:focus { border-color: #5b4cf0; }"
    ".primary-button { background-image: linear-gradient(to right, #5b4cf0, #4a3ee0); color: #ffffff; text-shadow: none;"
    "  border: none; border-radius: 10px; padding: 0 16px; min-height: 44px; font-weight: bold; font-size: 14px; }"
    ".primary-button:hover { background-image: linear-gradient(to right, #6a5cf5, #5648e8); }"
    /* chart rate box */
    ".rate-box { background: #e6f7ec; border-radius: 14px; padding: 16px; }"
    ".rate-value { color: #15803d; font-size: 26px; font-weight: bold; }"
    ".rate-label { color: #3f4a5a; font-size: 13px; }"
    /* quick actions */
    ".quick-button { border-radius: 14px; border: none; background-image: none; box-shadow: none; text-shadow: none;"
    "  padding: 16px 8px; color: #14143a; }"
    ".quick-icon { color: #4f46e5; }"
    ".quick-text { font-weight: bold; font-size: 14px; }"
    ".quick-purple { background: #e9e4ff; } .quick-green { background: #dbf4e4; }"
    ".quick-blue { background: #dfeaff; } .quick-orange { background: #ffe9d6; }"
    ".quick-button:hover { background-image: none; opacity: 0.8; }"
    /* table */
    "treeview.view { background: #ffffff; color: #14143a; font-size: 13px; }"
    "treeview.view:selected { background: #e9e4ff; color: #14143a; }"
    "treeview header button { background: #f6f7fc; background-image: none; border: none; border-bottom: 1px solid #e8e9f4;"
    "  border-radius: 0; box-shadow: none; min-height: 40px; padding: 0 8px; font-weight: bold; color: #3a3c5a; }"
    "scrolledwindow { border: none; }";

static GtkWidget *makeLabel(const char *text, const char *cssClass)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), cssClass);
    return label;
}

static void addClass(GtkWidget *widget, const char *cssClass)
{
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), cssClass);
}

/* Form label; a required field gets a red star */
static GtkWidget *makeFieldLabel(const char *text, int required)
{
    GtkWidget *label = makeLabel("", "field-label");
    char *markup = g_strdup_printf("%s%s", text, required ? " <span foreground=\"#dc2626\">*</span>" : "");
    gtk_label_set_markup(GTK_LABEL(label), markup);
    g_free(markup);
    return label;
}

/* Shows one page of the window and highlights its button in the sidebar */
static void showPage(const char *name)
{
    int i;
    gtk_stack_set_visible_child_name(GTK_STACK(pageStack), name);
    for (i = 0; i < NAV_COUNT; i++) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(navButtons[i]);
        if (strcmp(navNames[i], name) == 0) gtk_style_context_add_class(ctx, "nav-active");
        else                                gtk_style_context_remove_class(ctx, "nav-active");
    }
}

static void onNavClicked(GtkWidget *button, gpointer name)  { showPage((const char *)name); }

static GtkWidget *createSidebar(void)
{
    int i;
    static const char *navIcons[NAV_COUNT] = {"user-home-symbolic", "system-users-symbolic", "x-office-calendar-symbolic",
        "x-office-spreadsheet-symbolic", "x-office-document-symbolic", "document-open-recent-symbolic", "view-grid-symbolic"};
    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *brand = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *brandText = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *user = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *userText = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *divider = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *logo = gtk_image_new_from_icon_name("system-users-symbolic", GTK_ICON_SIZE_DND), *avatar, *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    char initials[3] = {0, 0, 0};

    addClass(side, "sidebar");
    gtk_widget_set_size_request(side, 232, -1);

    addClass(logo, "brand-logo");
    gtk_widget_set_valign(logo, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(brandText), makeLabel("Employee Payroll", "brand-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brandText), makeLabel("Management System", "brand-sub"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brand), logo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brand), brandText, FALSE, FALSE, 0);
    gtk_widget_set_margin_bottom(brand, 24);
    gtk_box_pack_start(GTK_BOX(side), brand, FALSE, FALSE, 0);

    for (i = 0; i < NAV_COUNT; i++) {
        GtkWidget *button;
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_icon_name(navIcons[i], GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), gtk_label_new(i == 6 ? "Reports" : navNames[i]), FALSE, FALSE, 0);
        button = gtk_button_new();
        gtk_container_add(GTK_CONTAINER(button), row);
        addClass(button, "nav-button");
        g_signal_connect(button, "clicked", G_CALLBACK(onNavClicked), (gpointer)navNames[i]);
        gtk_box_pack_start(GTK_BOX(side), button, FALSE, FALSE, 0);
        navButtons[i] = button;
    }

    gtk_box_pack_start(GTK_BOX(side), spacer, TRUE, TRUE, 0);       /* pushes the user block down */
    addClass(divider, "sidebar-divider");
    gtk_widget_set_margin_bottom(divider, 16);
    gtk_box_pack_start(GTK_BOX(side), divider, FALSE, FALSE, 0);

    initials[0] = g_ascii_toupper(g_get_user_name()[0]);
    avatar = gtk_label_new(initials);
    addClass(avatar, "avatar");
    gtk_widget_set_valign(avatar, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(userText), makeLabel(g_get_user_name(), "user-name"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(userText), makeLabel("Administrator", "user-role"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(user), avatar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(user), userText, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(side), user, FALSE, FALSE, 0);
    return side;
}

/* One coloured statistic card; returns the value and sub-text labels */
static GtkWidget *createStatCard(const char *title, const char *icon, const char *colorName,
                                 GtkWidget **valueOut, GtkWidget **subOut)
{
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *circle = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_LARGE_TOOLBAR);
    char cls[40];

    snprintf(cls, sizeof(cls), "stat-%s", colorName);
    addClass(card, "card");
    addClass(card, cls);
    snprintf(cls, sizeof(cls), "stat-icon-%s", colorName);
    addClass(circle, "stat-icon");
    addClass(circle, cls);
    gtk_widget_set_valign(circle, GTK_ALIGN_CENTER);

    *valueOut = makeLabel("0", "stat-value");
    gtk_label_set_ellipsize(GTK_LABEL(*valueOut), PANGO_ELLIPSIZE_END);
    *subOut   = makeLabel("", "stat-sub");
    gtk_label_set_ellipsize(GTK_LABEL(*subOut), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(*subOut), 20);
    {
        GtkWidget *t = makeLabel(title, "stat-title");
        gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(text), t, FALSE, FALSE, 0);
    }
    gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(text), *valueOut, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(text), *subOut, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), circle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), text, TRUE, TRUE, 0);
    gtk_widget_set_hexpand(card, TRUE);
    return card;
}

/* The dashboard form copies its values into the Attendance tab and
   reuses the same checks and saving code (onSaveAttendance) */
static void onDashSaveAttendance(GtkWidget *button, gpointer data)
{
    char *chosen = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(dashEmployeeCombo));
    char id[30] = "";

    if (chosen != NULL) {
        snprintf(id, sizeof(id), "%s", chosen);
        if (strstr(id, " - ") != NULL) *strstr(id, " - ") = '\0';
        g_free(chosen);
    }
    gtk_entry_set_text(GTK_ENTRY(attIdEntry), id);
    gtk_entry_set_text(GTK_ENTRY(attMonthEntry),    gtk_entry_get_text(GTK_ENTRY(dashMonthEntry)));
    gtk_entry_set_text(GTK_ENTRY(attWorkedEntry),   gtk_entry_get_text(GTK_ENTRY(dashWorkedEntry)));
    gtk_entry_set_text(GTK_ENTRY(attAbsentEntry),   gtk_entry_get_text(GTK_ENTRY(dashAbsentEntry)));
    gtk_entry_set_text(GTK_ENTRY(attOvertimeEntry), gtk_entry_get_text(GTK_ENTRY(dashOvertimeEntry)));
    onSaveAttendance(NULL, NULL);
}

static void onDashSearchChanged(GtkWidget *entry, gpointer data) { refreshDashboardTable(); }
static void onQuickAddEmployee(GtkWidget *button, gpointer data) { onAddEmployee(NULL, NULL); }
static void onQuickRecord(GtkWidget *button, gpointer data)      { showPage("Dashboard"); gtk_widget_grab_focus(dashWorkedEntry); }
static void onQuickPayslip(GtkWidget *button, gpointer data)     { showPage("Payslip"); }
static void onQuickReports(GtkWidget *button, gpointer data)     { showPage("Report"); }

static GtkWidget *createQuickButton(const char *icon, const char *label, const char *cssClass, GCallback function)
{
    GtkWidget *button = createButton("", function);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *iconLabel = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_DND), *textLabel = gtk_label_new(label);

    addClass(iconLabel, "quick-icon");
    addClass(textLabel, "quick-text");
    gtk_box_pack_start(GTK_BOX(box), iconLabel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), textLabel, FALSE, FALSE, 0);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_container_remove(GTK_CONTAINER(button), gtk_bin_get_child(GTK_BIN(button)));
    gtk_container_add(GTK_CONTAINER(button), box);
    addClass(button, "quick-button");
    addClass(button, cssClass);
    gtk_widget_set_hexpand(button, TRUE);
    return button;
}

/* A day was picked in the date chip calendar: show that month on the dashboard */
static void onDashDatePicked(GtkCalendar *calendar, gpointer data)
{
    guint year, mon, day;
    char text[40], newMonth[16];

    gtk_calendar_get_date(calendar, &year, &mon, &day);
    snprintf(text, sizeof(text), "%04u-%02u-%02u", year, mon + 1, day);
    snprintf(newMonth, sizeof(newMonth), "%02u-%04u", mon + 1, year);
    gtk_label_set_text(GTK_LABEL(dashDateLabel), text);
    /* close only when a day was clicked, not while browsing to another month */
    if (strcmp(newMonth, dashMonth) == 0) gtk_popover_popdown(GTK_POPOVER(dashDatePopover));
    snprintf(dashMonth, sizeof(dashMonth), "%s", newMonth);
    gtk_entry_set_text(GTK_ENTRY(dashMonthEntry), dashMonth);
    refreshDashboard();
}

static GtkWidget *createDashboardTab(void)
{
    const char *titles[] = {"#", "Employee ID", "Name", "Month", "Worked", "Absent", "Overtime", "Status"};
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *titleBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *cards = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *bottom = gtk_grid_new();
    GtkWidget *form = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *grid = gtk_grid_new();
    GtkWidget *chartCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *chartRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *rateBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *recentCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *quickCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *quickGrid = gtk_grid_new();
    GtkWidget *dateLabel, *tree, *scroll, *saveButton;
    char today[20], dateText[40], month[10], subtitle[100];

    gtk_container_set_border_width(GTK_CONTAINER(page), 24);

    /* header: title, welcome line, date */
    getToday(today);
    snprintf(dateText, sizeof(dateText), "%s", today);
    snprintf(subtitle, sizeof(subtitle), "Welcome back, %s  |  %s", g_get_user_name(), COMPANY_NAME);
    {
        GtkWidget *chipBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *calendar = gtk_calendar_new();

        dashDateLabel = gtk_label_new(dateText);
        gtk_box_pack_start(GTK_BOX(chipBox), gtk_image_new_from_icon_name("x-office-calendar-symbolic", GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(chipBox), dashDateLabel, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(chipBox), gtk_image_new_from_icon_name("pan-down-symbolic", GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
        dateLabel = gtk_menu_button_new();
        gtk_container_add(GTK_CONTAINER(dateLabel), chipBox);
        addClass(dateLabel, "date-chip");
        gtk_widget_set_tooltip_text(dateLabel, "Pick a date to see that month on the dashboard");

        dashDatePopover = gtk_popover_new(dateLabel);
        gtk_container_set_border_width(GTK_CONTAINER(dashDatePopover), 8);
        gtk_container_add(GTK_CONTAINER(dashDatePopover), calendar);
        gtk_widget_show(calendar);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(dateLabel), dashDatePopover);
        g_signal_connect(calendar, "day-selected", G_CALLBACK(onDashDatePicked), NULL);
    }
    gtk_widget_set_valign(dateLabel, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(titleBox), makeLabel("Dashboard", "page-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titleBox), makeLabel(subtitle, "page-sub"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), titleBox, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(top), dateLabel, FALSE, FALSE, 0);

    /* statistic cards */
    gtk_box_pack_start(GTK_BOX(cards), createStatCard("Total Employees", "system-users-symbolic", "blue", &dashTotalValue, &dashTotalSub), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(cards), createStatCard("Attendance Recorded", "object-select-symbolic", "green", &dashRecordedValue, &dashRecordedSub), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(cards), createStatCard("Absent Days", "x-office-calendar-symbolic", "orange", &dashAbsentValue, &dashAbsentSub), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(cards), createStatCard("Payroll (This Month)", "x-office-spreadsheet-symbolic", "purple", &dashPayrollValue, &dashPayrollSub), TRUE, TRUE, 0);
    gtk_box_set_homogeneous(GTK_BOX(cards), TRUE);

    /* add attendance form */
    addClass(form, "card");
    gtk_widget_set_hexpand(form, TRUE);
    gtk_box_pack_start(GTK_BOX(form), makeLabel("Add Attendance", "card-title"), FALSE, FALSE, 0);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
    dashEmployeeCombo = gtk_combo_box_text_new();
    dashMonthEntry    = gtk_entry_new();
    dashWorkedEntry   = gtk_entry_new();
    dashAbsentEntry   = gtk_entry_new();
    dashOvertimeEntry = gtk_entry_new();
    getCurrentMonth(month);
    gtk_entry_set_text(GTK_ENTRY(dashMonthEntry), month);
    gtk_entry_set_text(GTK_ENTRY(dashAbsentEntry), "0");
    gtk_entry_set_text(GTK_ENTRY(dashOvertimeEntry), "0");
    gtk_entry_set_width_chars(GTK_ENTRY(dashMonthEntry), 4);
    gtk_entry_set_width_chars(GTK_ENTRY(dashWorkedEntry), 4);
    gtk_entry_set_width_chars(GTK_ENTRY(dashAbsentEntry), 4);
    gtk_entry_set_width_chars(GTK_ENTRY(dashOvertimeEntry), 4);
    gtk_widget_set_hexpand(dashEmployeeCombo, TRUE);
    gtk_widget_set_hexpand(dashWorkedEntry, TRUE);
    gtk_widget_set_hexpand(dashAbsentEntry, TRUE);
    gtk_widget_set_hexpand(dashOvertimeEntry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), makeFieldLabel("Employee", 1), 0, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), makeFieldLabel("Pay Month (MM-YYYY)", 1), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), dashEmployeeCombo, 0, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), dashMonthEntry, 2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), makeFieldLabel("Days Worked", 1), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), makeFieldLabel("Days Absent", 1), 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), makeFieldLabel("Overtime Hours (0-60)", 0), 2, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), dashWorkedEntry, 0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), dashAbsentEntry, 1, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), dashOvertimeEntry, 2, 3, 1, 1);
    saveButton = createButton("Save Attendance", G_CALLBACK(onDashSaveAttendance));
    addClass(saveButton, "primary-button");
    gtk_box_pack_start(GTK_BOX(form), grid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(form), saveButton, FALSE, FALSE, 0);

    /* attendance overview chart + overall rate */
    addClass(chartCard, "card");
    gtk_widget_set_hexpand(chartCard, TRUE);
    gtk_box_pack_start(GTK_BOX(chartCard), makeLabel("Attendance Overview", "card-title"), FALSE, FALSE, 0);
    dashChartArea = gtk_drawing_area_new();
    gtk_widget_set_size_request(dashChartArea, 160, 190);
    gtk_widget_set_hexpand(dashChartArea, TRUE);
    g_signal_connect(dashChartArea, "draw", G_CALLBACK(onDrawChart), NULL);
    dashRateLabel = makeLabel("0%", "rate-value");
    addClass(rateBox, "rate-box");
    gtk_widget_set_valign(rateBox, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(rateBox), dashRateLabel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rateBox), makeLabel("Attendance Rate", "rate-label"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(chartRow), dashChartArea, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(chartRow), rateBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(chartCard), chartRow, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(middle), form, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(middle), chartCard, TRUE, TRUE, 0);


    /* recent attendance records */
    tree = createTable(titles, 8, &dashRecentStore);
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(tree), GTK_TREE_VIEW_GRID_LINES_HORIZONTAL);
    {   /* colour only the Status column: the other columns ignore hidden column 8 */
        int c;
        for (c = 0; c < 7; c++) {
            GtkTreeViewColumn *column = gtk_tree_view_get_column(GTK_TREE_VIEW(tree), c);
            GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
            gtk_cell_layout_clear_attributes(GTK_CELL_LAYOUT(column), GTK_CELL_RENDERER(cells->data));
            gtk_cell_layout_add_attribute(GTK_CELL_LAYOUT(column), GTK_CELL_RENDERER(cells->data), "text", c);
            g_object_set(cells->data, "ypad", 10, "xpad", 8, NULL);      /* 40px rows */
            g_list_free(cells);
        }
        {
            GtkTreeViewColumn *column = gtk_tree_view_get_column(GTK_TREE_VIEW(tree), 7);
            GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
            g_object_set(cells->data, "ypad", 10, "xpad", 8, "weight", 700, NULL);
            g_list_free(cells);
        }
    }
    dashSearchEntry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(dashSearchEntry), "Search by ID or name...");
    gtk_entry_set_width_chars(GTK_ENTRY(dashSearchEntry), 18);
    g_signal_connect(dashSearchEntry, "search-changed", G_CALLBACK(onDashSearchChanged), NULL);
    scroll = makeScrollable(tree);
    gtk_widget_set_size_request(scroll, -1, 200);
    addClass(recentCard, "card");
    gtk_widget_set_hexpand(recentCard, TRUE);
    {
        GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
        gtk_box_pack_start(GTK_BOX(head), makeLabel("Recent Attendance Records", "card-title"), TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(head), dashSearchEntry, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(recentCard), head, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(recentCard), scroll, TRUE, TRUE, 0);

    /* quick actions */
    addClass(quickCard, "card");
    gtk_widget_set_size_request(quickCard, 300, -1);
    gtk_widget_set_hexpand(quickCard, FALSE);      /* the table gets the extra width */
    gtk_box_pack_start(GTK_BOX(quickCard), makeLabel("Quick Actions", "card-title"), FALSE, FALSE, 0);
    gtk_grid_set_row_spacing(GTK_GRID(quickGrid), 16);
    gtk_grid_set_column_spacing(GTK_GRID(quickGrid), 16);
    gtk_grid_set_row_homogeneous(GTK_GRID(quickGrid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(quickGrid), TRUE);
    gtk_grid_attach(GTK_GRID(quickGrid), createQuickButton("contact-new-symbolic", "Add Employee", "quick-purple", G_CALLBACK(onQuickAddEmployee)), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(quickGrid), createQuickButton("x-office-calendar-symbolic", "Record Attendance", "quick-green", G_CALLBACK(onQuickRecord)), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(quickGrid), createQuickButton("x-office-document-symbolic", "Generate Payslip", "quick-blue", G_CALLBACK(onQuickPayslip)), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(quickGrid), createQuickButton("view-grid-symbolic", "View Reports", "quick-orange", G_CALLBACK(onQuickReports)), 1, 1, 1, 1);
    gtk_box_pack_start(GTK_BOX(quickCard), quickGrid, TRUE, TRUE, 0);

    gtk_grid_set_column_spacing(GTK_GRID(bottom), 16);
    gtk_widget_set_vexpand(recentCard, TRUE);
    gtk_widget_set_vexpand(quickCard, TRUE);
    gtk_grid_attach(GTK_GRID(bottom), recentCard, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(bottom), quickCard, 1, 0, 1, 1);

    gtk_box_pack_start(GTK_BOX(page), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), cards, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), middle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), bottom, TRUE, TRUE, 0);

    /* scroll bars appear on small screens instead of cutting the page */
    scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), page);
    return scroll;
}

/* ================================================================
 *  MAIN WINDOW
 * ================================================================ */

/* At start-up: reminds the user how many employees still wait for
   the salary of the current month (terminated employees are not counted) */
static void notifyUnpaidEmployees(void)
{
    char month[10], message[200];
    int i, unpaid = 0;

    getCurrentMonth(month);
    for (i = 0; i < employeeCount; i++) {
        if (strcmp(employees[i].status, "Terminated") != 0 &&
            findPayroll(employees[i].id, month) == -1) {
            unpaid++;
        }
    }
    if (unpaid > 0) {
        snprintf(message, sizeof(message), "%d employee(s) have not been paid for %s yet.",
                 unpaid, month);
        showNotification("Payroll reminder", message);
    }
}

/* When the window is closed: save everything, then quit */
static void onWindowClosed(GtkWidget *window, gpointer data)
{
    saveAllData();
    stopNotifications();
    gtk_main_quit();
}

/* Puts a page under a header (icon, title, subtitle, today's date) and inside a white card */
static GtkWidget *wrapPage(const char *icon, const char *title, const char *subtitle, GtkWidget *content)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    GtkWidget *titleBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *iconBox = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_LARGE_TOOLBAR);
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *dateLabel;
    char today[20];

    gtk_container_set_border_width(GTK_CONTAINER(page), 24);
    addClass(iconBox, "header-icon");
    gtk_widget_set_valign(iconBox, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(titleBox), makeLabel(title, "page-title"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titleBox), makeLabel(subtitle, "page-sub"), FALSE, FALSE, 0);
    getToday(today);
    dateLabel = makeLabel(today, "date-chip");
    gtk_widget_set_valign(dateLabel, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(header), iconBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), titleBox, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(header), dateLabel, FALSE, FALSE, 0);

    addClass(card, "card");
    gtk_widget_set_vexpand(card, TRUE);
    gtk_box_pack_start(GTK_BOX(card), content, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(page), header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), card, TRUE, TRUE, 0);
    return makeScrollable(page);
}

int main(int argc, char *argv[])
{
    GtkWidget *mainBox;
    GtkCssProvider *css;

    gtk_init(&argc, &argv);
    css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, STYLE_SHEET, -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    loadAllData();       /* no crash if the files do not exist yet */
    startNotifications();

    mainWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(mainWindow), "Employee Payroll Management System");
    gtk_window_set_default_size(GTK_WINDOW(mainWindow), 1280, 720);
    gtk_window_maximize(GTK_WINDOW(mainWindow));      /* use the whole screen, like the design */
    g_signal_connect(mainWindow, "destroy", G_CALLBACK(onWindowClosed), NULL);

    mainBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    /* sidebar on the left, one page at a time on the right */
    pageStack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(pageStack), createDashboardTab(),  "Dashboard");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("system-users-symbolic", "Employees", "Register, update and manage your staff", createEmployeesTab()),  "Employees");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("x-office-calendar-symbolic", "Attendance", "Record days worked, absences and overtime", createAttendanceTab()), "Attendance");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("x-office-spreadsheet-symbolic", "Salary & Deductions", "Calculate salaries and review deductions", createSalaryTab()),     "Salary & Deductions");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("x-office-document-symbolic", "Payslip", "Generate and export employee payslips", createPayslipTab()),    "Payslip");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("document-open-recent-symbolic", "History", "Every payroll operation, with filters", createHistoryTab()),    "History");
    gtk_stack_add_named(GTK_STACK(pageStack), wrapPage("view-grid-symbolic", "Reports", "Monthly payroll summary report", createReportTab()),     "Report");

    gtk_box_pack_start(GTK_BOX(mainBox), createSidebar(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mainBox), pageStack, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(mainWindow), mainBox);

    /* Fill all tables with the loaded data */
    refreshDashboard();
    refreshEmployeeTable();
    refreshAttendanceTable();
    refreshPayrollTable();
    refreshHistoryTable();

    gtk_widget_show_all(mainWindow);
    showPage("Dashboard");
    notifyUnpaidEmployees();
    gtk_main();
    return 0;
}
