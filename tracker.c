/* tracker.c - Attendance Tracker (your code).
   Login now happens on the web page, so server.c starts this program as:
   tracker <division> <roll>                                              */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MAX 20
#define STUDENT_FILE "students.txt"

struct Subject {
    char name[50];
    int total;
    int attended;
};

struct Subject s[MAX];
int count = 0;
char fileName[50];        // attendance file of that student

// Load saved attendance from dynamic tabular file
void loadData() {
    FILE *fp = fopen(fileName, "r");
    if (fp == NULL) return;

    char line[256];
    while (count < MAX && fgets(line, sizeof(line), fp)) {
        // Skip border lines (+---+) and header row (| Subject ...)
        if (line[0] == '+' || strstr(line, "| Subject ") != NULL) {
            continue;
        }

        // Parse row formatted as: | Subject Name | 12 | 10 |
        if (sscanf(line, " | %49[^|]| %d | %d |", s[count].name, &s[count].total, &s[count].attended) == 3) {
            // Trim trailing padding spaces from subject name
            int len = strlen(s[count].name);
            while (len > 0 && s[count].name[len - 1] == ' ') {
                s[count].name[--len] = '\0';
            }
            count++;
        }
    }
    fclose(fp);
}

// Helper function to print a dynamic horizontal border
void printBorder(FILE *fp, int nameWidth) {
    fprintf(fp, "+");
    for (int i = 0; i < nameWidth + 2; i++) fprintf(fp, "-");
    fprintf(fp, "+-----------+----------+\n");
}

// Save attendance in an auto-aligned box table
void saveData() {
    FILE *fp = fopen(fileName, "w");
    if (fp == NULL) {
        printf("Error saving data!\n");
        return;
    }

    // 1. Find the longest subject name (minimum width = 7 for "Subject")
    int nameWidth = 7;
    for (int i = 0; i < count; i++) {
        int len = strlen(s[i].name);
        if (len > nameWidth) {
            nameWidth = len;
        }
    }

    // 2. Print top border & header
    printBorder(fp, nameWidth);
    fprintf(fp, "| %-*s | %-9s | %-8s |\n", nameWidth, "Subject", "Total Lec", "Attended");
    printBorder(fp, nameWidth);

    // 3. Print each subject row dynamically padded to nameWidth
    for (int i = 0; i < count; i++) {
        fprintf(fp, "| %-*s | %-9d | %-8d |\n", nameWidth, s[i].name, s[i].total, s[i].attended);
    }

    // 4. Print bottom border
    printBorder(fp, nameWidth);
    fclose(fp);
}


// Add new subject
void addSubject() {
    if (count >= MAX) {
        printf("Subject limit reached!\n");
        return;
    }

    printf("Enter subject name: ");
    getchar();
    fgets(s[count].name, 50, stdin);

    s[count].name[strcspn(s[count].name, "\n")] = '\0';

    if (strlen(s[count].name) == 0) {
        printf("Invalid subject name!\n");
        return;
    }

    for (int i = 0; i < count; i++) {
        if (strcmp(s[i].name, s[count].name) == 0) {
            printf("Subject already exists!\n");
            return;
        }
    }

    s[count].total = 0;
    s[count].attended = 0;

    count++;
    saveData();

    printf("Subject added successfully!\n");
}

// Mark attendance
void markAttendance(int present) {
    int choice;

    if (count == 0) {
        printf("No subjects available!\n");
        return;
    }

    display:
    printf("\nSelect Subject:\n");

    for (int i = 0; i < count; i++) {
        printf("%d. %s\n", i + 1, s[i].name);
    }

    printf("Enter choice: ");
    scanf("%d", &choice);

    if (choice < 1 || choice > count) {
        printf("Invalid choice!\n");
        return;
    }

    s[choice - 1].total++;

    if (present)
        s[choice - 1].attended++;

    saveData();

    printf("Attendance updated successfully!\n");
}

// Display attendance
void displayAttendance() {
    if (count == 0) {
        printf("\nNo subjects added yet.\n");
        return;
    }

    printf("\n========== ATTENDANCE REPORT ==========\n");

    for (int i = 0; i < count; i++) {
        float percentage = 0;

        if (s[i].total > 0) {
            percentage = (float)s[i].attended /
                         s[i].total * 100;
        }

        printf("\nSubject: %s\n", s[i].name);
        printf("Total Lectures: %d\n", s[i].total);
        printf("Attended: %d\n", s[i].attended);
        printf("Absent: %d\n",
               s[i].total - s[i].attended);

        printf("Attendance: %.2f%%\n", percentage);

        if (percentage >= 75)
            printf("Status: Above 75%%\n");
        else
            printf("Status: Below 75%%\n");

        printf("----------------------------------\n");
    }
}

int main(int argc, char *argv[]) {
    int choice;

    if (argc != 3) {
        printf("Please log in from the website.\n");
        return 1;
    }
    sprintf(fileName, "attendance_%.9s_%d.txt", argv[1], atoi(argv[2]));
    loadData();

    printf("\n==================================");
    printf("\n      ATTENDANCE TRACKER");
    printf("\n==================================");

    do {
        printf("\n\n1. Add Subject");
        printf("\n2. Mark Present (+)");
        printf("\n3. Mark Absent (-)");
        printf("\n4. View Attendance");
        printf("\n5. Exit");

        printf("\n\nEnter your choice: ");
        scanf("%d", &choice);

        switch (choice) {
            case 1:
                addSubject();
                break;

            case 2:
                markAttendance(1);
                break;

            case 3:
                markAttendance(0);
                break;

            case 4:
                displayAttendance();
                break;

            case 5:
                saveData();
                printf("\nData saved successfully!");
                printf("\nThank you for using Attendance Tracker!");
                break;

            default:
                printf("\nInvalid choice!");
        }

    } while (choice != 5);

    return 0;
}