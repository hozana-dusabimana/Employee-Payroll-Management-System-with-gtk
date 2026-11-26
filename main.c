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
 */
#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>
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

/* Called after every change: save the files and update all the tables */
static void saveAndRefresh(void)
{
    saveAllData();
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

static GtkWidget *createAttendanceTab(void)
{
    const char *titles[] = {"Employee ID", "Name", "Month", "Days Worked", "Days Absent", "Overtime Hours"};
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *grid = createGrid();
    GtkWidget *tree;
    char month[10];

    getCurrentMonth(month);
    attIdEntry       = addEntryRow(grid, 0, "Employee ID:", "");
    attMonthEntry    = addEntryRow(grid, 1, "Pay month (MM-YYYY):", month);
    attWorkedEntry   = addEntryRow(grid, 2, "Days worked:", "");
    attAbsentEntry   = addEntryRow(grid, 3, "Days absent:", "0");
    attOvertimeEntry = addEntryRow(grid, 4, "Overtime hours (0-60):", "0");
    gtk_grid_attach(GTK_GRID(grid), createButton("Save Attendance", G_CALLBACK(onSaveAttendance)), 1, 5, 1, 1);

    tree = createTable(titles, 6, &attendanceStore);

    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_box_pack_start(GTK_BOX(box), grid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Rows in red: more than 3 days absent"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), makeScrollable(tree), TRUE, TRUE, 0);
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
    GtkWidget *deductionTree, *payrollTree, *label;
    char month[10];

    getCurrentMonth(month);
    salIdEntry    = addEntryRow(grid, 0, "Employee ID:", "");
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
    gtk_box_pack_start(GTK_BOX(box), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), makeScrollable(payrollTree), TRUE, TRUE, 0);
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
        char message[200];
        if (saveTextToFile(fileName, text)) {
            sprintf(message, "Saved to file: %s", fileName);
            showInfo(message);
            exported = 1;
        } else {
            showError("Could not create the file.");
        }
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
    slipMonthEntry = addEntryRow(grid, 2, "Pay month (MM-YYYY):", month);
    gtk_grid_attach(GTK_GRID(grid), createButton("Generate Payslip", G_CALLBACK(onGeneratePayslip)), 1, 3, 1, 1);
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
    gtk_entry_set_placeholder_text(GTK_ENTRY(historyFilterEntry), "e.g. E001 or 03-2026");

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
    return grid;
}

/* ================================================================
 *  MAIN WINDOW
 * ================================================================ */

/* When the window is closed: save everything, then quit */
static void onWindowClosed(GtkWidget *window, gpointer data)
{
    saveAllData();
    gtk_main_quit();
}

int main(int argc, char *argv[])
{
    GtkWidget *mainBox, *header, *notebook;

    gtk_init(&argc, &argv);
    loadAllData();       /* no crash if the files do not exist yet */

    mainWindow = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(mainWindow), "Employee Payroll Management System");
    gtk_window_set_default_size(GTK_WINDOW(mainWindow), 1050, 650);
    g_signal_connect(mainWindow, "destroy", G_CALLBACK(onWindowClosed), NULL);

    mainBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);

    header = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(header),
        "<span size='x-large' weight='bold'>Employee Payroll Management System</span>");
    gtk_widget_set_margin_top(header, 10);
    gtk_widget_set_margin_bottom(header, 5);

    notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createEmployeesTab(),  gtk_label_new("Employees"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createAttendanceTab(), gtk_label_new("Attendance"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createSalaryTab(),     gtk_label_new("Salary & Deductions"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createPayslipTab(),    gtk_label_new("Payslip"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createHistoryTab(),    gtk_label_new("History"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), createReportTab(),     gtk_label_new("Report"));

    gtk_box_pack_start(GTK_BOX(mainBox), header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mainBox), notebook, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(mainWindow), mainBox);

    /* Fill all tables with the loaded data */
    refreshEmployeeTable();
    refreshAttendanceTable();
    refreshPayrollTable();
    refreshHistoryTable();

    gtk_widget_show_all(mainWindow);
    gtk_main();
    return 0;
}
