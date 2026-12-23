/* server.c - small web server for Attendrix
   Handles Register / Login and runs tracker (the attendance program). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <stdarg.h>

#ifdef _WIN32
  #include <winsock2.h>
  typedef int socklen_t;
  #define TRACKER ".\\tracker.exe"
#else
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <signal.h>
  typedef int SOCKET;
  #define INVALID_SOCKET -1
  #define closesocket close
  #define TRACKER "./tracker"
#endif

#define PORT 8080
#define STUDENT_FILE "students.txt"
#define PAGE_SIZE 65536
#define MAX_SESSIONS 20
#define MAX_WAITING 16

struct Student {
    char name[50];
    char div[10];
    int roll;
    char pass[20];
};

struct Session {
    char id[33];              /* random code kept in the browser cookie */
    struct Student st;
    char message[100];        /* last message from the C program        */
    char output[4096];        /* everything the C program last printed  */
};

struct Session sessions[MAX_SESSIONS];
int nextSession = 0;

/* ---------- login code (same logic as your program) ---------- */

void hashPassword(struct Student *st) {
    char text[64];
    unsigned long long h = 14695981039346656037ULL;

    sprintf(text, "%s|%d|%s", st->div, st->roll, st->pass);

    for (int r = 0; r < 10000; r++) {
        for (int i = 0; text[i] != '\0'; i++) {
            h ^= (unsigned char)text[i];
            h *= 1099511628211ULL;
        }
    }
    sprintf(st->pass, "%016llx", h);
}

int findStudent(const char *div, int roll, struct Student *st) {
    FILE *fp = fopen(STUDENT_FILE, "r");
    if (fp == NULL) return 0;

    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        if (sscanf(line, "%49[^|]|%9[^|]|%d|%19[^\n]",
                   st->name, st->div, &st->roll, st->pass) == 4 &&
            strcmp(st->div, div) == 0 && st->roll == roll) {
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}

/* ---------- reading form data ---------- */

int hexValue(char c) {
    if (isdigit((unsigned char)c)) return c - '0';
    return tolower((unsigned char)c) - 'a' + 10;
}

/* Copy the value of one form field (name=value&...) into out */
void getField(const char *body, const char *key, char *out, int size) {
    int keyLen = strlen(key), n = 0;
    const char *p = body;

    while (p && *p) {
        if (strncmp(p, key, keyLen) == 0 && p[keyLen] == '=') {
            p += keyLen + 1;
            while (*p && *p != '&' && n < size - 1) {
                char c = *p++;
                if (c == '+') c = ' ';
                else if (c == '%' && isxdigit((unsigned char)p[0]) &&
                                     isxdigit((unsigned char)p[1])) {
                    c = (char)(hexValue(p[0]) * 16 + hexValue(p[1]));
                    p += 2;
                }
                if (!iscntrl((unsigned char)c)) out[n++] = c;
            }
            break;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    out[n] = '\0';
}

int readStudent(const char *body, struct Student *st) {
    char number[12];

    getField(body, "name", st->name, sizeof(st->name));
    getField(body, "div", st->div, sizeof(st->div));
    getField(body, "roll", number, sizeof(number));
    getField(body, "pass", st->pass, sizeof(st->pass));
    st->roll = atoi(number);

    for (int i = 0; st->div[i] != '\0'; i++) {
        if (!isalnum((unsigned char)st->div[i])) return 0;
        st->div[i] = toupper((unsigned char)st->div[i]);
    }

    return st->name[0] && st->div[0] && st->pass[0] &&
           st->roll > 0 && !strchr(st->name, '|');
}

/* ---------- running the attendance program ---------- */

/* Type "input" into tracker and keep what it prints */
void runTracker(struct Session *se, const char *input) {
    char command[200];

    FILE *fp = fopen("input.tmp", "w");
    if (fp == NULL) return;
    fputs(input, fp);
    fclose(fp);

    sprintf(command, "%s %s %d < input.tmp > output.tmp",
            TRACKER, se->st.div, se->st.roll);
    int status = system(command);

    se->output[0] = '\0';
    fp = fopen("output.tmp", "r");
    if (fp) {
        size_t n = fread(se->output, 1, sizeof(se->output) - 1, fp);
        se->output[n] = '\0';
        fclose(fp);
    }
    if (status != 0)
        strcpy(se->message, "Could not run tracker. Compile tracker.c first.");

    remove("input.tmp");
    remove("output.tmp");
}

void pickMessage(struct Session *se) {
    const char *known[] = {
        "Subject added successfully!", "Subject already exists!",
        "Subject limit reached!", "Invalid subject name!",
        "Attendance updated successfully!", "Invalid choice!",
        "Error saving data!"
    };
    for (int i = 0; i < 7; i++)
        if (strstr(se->output, known[i])) {
            strcpy(se->message, known[i]);
            return;
        }
}

/* ---------- building pages ---------- */

/* Add formatted text to the end of a buffer */
void add(char *buf, int size, const char *format, ...) {
    int used = strlen(buf);
    va_list args;
    va_start(args, format);
    vsnprintf(buf + used, size - used, format, args);
    va_end(args);
}

/* Make user text safe to show inside HTML */
void addSafe(char *buf, int size, const char *text) {
    for (; *text; text++) {
        if (*text == '<') add(buf, size, "&lt;");
        else if (*text == '>') add(buf, size, "&gt;");
        else if (*text == '&') add(buf, size, "&amp;");
        else if (*text == '"') add(buf, size, "&quot;");
        else add(buf, size, "%c", *text);
    }
}

void sendAll(SOCKET c, const char *data, int length) {
    while (length > 0) {
        int n = send(c, data, length, 0);
        if (n <= 0) return;
        data += n;
        length -= n;
    }
}

void reply(SOCKET c, const char *type, const char *body) {
    char head[300];
    sprintf(head, "HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\n"
                  "Content-Length: %d\r\nCache-Control: no-store\r\n"
                  "Connection: close\r\n\r\n", type, (int)strlen(body));
    sendAll(c, head, strlen(head));
    sendAll(c, body, strlen(body));
}

void redirect(SOCKET c, const char *where, const char *cookie) {
    char head[300];
    sprintf(head, "HTTP/1.1 303 See Other\r\nLocation: %s\r\n", where);
    if (cookie)
        sprintf(head + strlen(head),
                "Set-Cookie: sid=%s; HttpOnly; SameSite=Strict; Path=/\r\n", cookie);
    strcat(head, "Content-Length: 0\r\nConnection: close\r\n\r\n");
    sendAll(c, head, strlen(head));
}

/* Read a file from the web folder and fill in its {{PLACEHOLDERS}} */
void sendPage(SOCKET c, const char *file, const char *type,
              const char *keys[], const char *values[], int count) {
    static char raw[PAGE_SIZE], page[PAGE_SIZE];
    char path[100];
    sprintf(path, "web/%s", file);

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        reply(c, "text/plain", "Page file missing. Start the server from the project folder.");
        return;
    }
    size_t n = fread(raw, 1, sizeof(raw) - 1, fp);
    raw[n] = '\0';
    fclose(fp);

    page[0] = '\0';
    for (char *p = raw; *p; ) {
        int found = 0;
        for (int i = 0; i < count; i++) {
            if (strncmp(p, keys[i], strlen(keys[i])) == 0) {
                add(page, PAGE_SIZE, "%s", values[i]);
                p += strlen(keys[i]);
                found = 1;
                break;
            }
        }
        if (!found) add(page, PAGE_SIZE, "%c", *p++);
    }
    reply(c, type, page);
}

/* login.html or register.html with an optional message */
void formPage(SOCKET c, const char *file, const char *text, const char *kind) {
    char box[200] = "";
    if (text) sprintf(box, "<p class=\"alert %s\">%s</p>", kind, text);

    const char *keys[] = { "{{MESSAGE}}" };
    const char *values[] = { box };
    sendPage(c, file, "text/html", keys, values, 1);
}

void dashboard(SOCKET c, struct Session *se) {
    static char cards[40000];
    char fileName[50], line[256], name[50], safe[400] = "", out[20000] = "";
    char message[200] = "", div[20], roll[20], subjects[20], overall[20];
    int total, attended, count = 0, allTotal = 0, allAttended = 0;

    runTracker(se, "4\n5\n");          /* 4 = View Attendance, 5 = Exit */

    /* draw one card for every row in the file saved by the tracker */
    cards[0] = '\0';
    sprintf(fileName, "attendance_%s_%d.txt", se->st.div, se->st.roll);
    FILE *fp = fopen(fileName, "r");
    while (fp && count < 20 && fgets(line, sizeof(line), fp)) {
        if (line[0] == '+' || strstr(line, "| Subject ") != NULL) continue;
        if (sscanf(line, " | %49[^|]| %d | %d |", name, &total, &attended) != 3) continue;

        int len = strlen(name);
        while (len > 0 && name[len - 1] == ' ') name[--len] = '\0';

        float percent = total > 0 ? (float)attended / total * 100 : 0;
        const char *state = total == 0 ? "new" : percent >= 75 ? "good" : "low";
        const char *label = total == 0 ? "No lectures yet"
                          : percent >= 75 ? "Above 75%" : "Below 75%";
        count++;
        allTotal += total;
        allAttended += attended;

        add(cards, sizeof(cards), "<article class=\"card %s\"><header><h3>", state);
        addSafe(cards, sizeof(cards), name);
        add(cards, sizeof(cards),
            "</h3><span class=\"badge\">%s</span></header>"
            "<p class=\"percent\">%.2f%%</p>"
            "<div class=\"bar\"><i style=\"width:%.0f%%\"></i></div>"
            "<dl><div><dt>Total</dt><dd>%d</dd></div>"
            "<div><dt>Attended</dt><dd>%d</dd></div>"
            "<div><dt>Absent</dt><dd>%d</dd></div></dl>"
            "<form method=\"post\" action=\"/mark\">"
            "<input type=\"hidden\" name=\"choice\" value=\"%d\">"
            "<button class=\"present\" name=\"type\" value=\"present\">+ Present</button>"
            "<button class=\"absent\" name=\"type\" value=\"absent\">&minus; Absent</button>"
            "</form></article>",
            label, percent, percent, total, attended, total - attended, count);
    }
    if (fp) fclose(fp);

    if (count == 0)
        strcpy(cards, "<p class=\"empty\">No subjects yet. Add your first subject above.</p>");

    addSafe(safe, sizeof(safe), se->st.name);
    addSafe(out, sizeof(out), se->output);
    if (se->message[0]) sprintf(message, "<p class=\"toast\">%s</p>", se->message);
    se->message[0] = '\0';

    sprintf(div, "%s", se->st.div);
    sprintf(roll, "%d", se->st.roll);
    sprintf(subjects, "%d", count);
    if (allTotal > 0) sprintf(overall, "%.1f%%", (float)allAttended / allTotal * 100);
    else strcpy(overall, "--");

    const char *keys[] = { "{{NAME}}", "{{DIV}}", "{{ROLL}}", "{{SUBJECTS}}",
                           "{{OVERALL}}", "{{MESSAGE}}", "{{CARDS}}", "{{OUTPUT}}" };
    const char *values[] = { safe, div, roll, subjects, overall, message, cards, out };
    sendPage(c, "dashboard.html", "text/html", keys, values, 8);
}

/* ---------- sessions ---------- */

struct Session *findSession(const char *request) {
    const char *p = strstr(request, "sid=");
    if (p == NULL) return NULL;
    for (int i = 0; i < MAX_SESSIONS; i++)
        if (sessions[i].id[0] && strncmp(p + 4, sessions[i].id, 32) == 0)
            return &sessions[i];
    return NULL;
}

struct Session *newSession(const struct Student *st) {
    struct Session *se = &sessions[nextSession];
    nextSession = (nextSession + 1) % MAX_SESSIONS;

    memset(se, 0, sizeof(*se));
    for (int i = 0; i < 32; i++) se->id[i] = "0123456789abcdef"[rand() % 16];
    se->st = *st;
    return se;
}

/* ---------- handling one request from the browser ---------- */

void handle(SOCKET c) {
    static char req[8192];
    int used = 0;

    /* read the headers and then the whole form body */
    while (used < (int)sizeof(req) - 1) {
        int n = recv(c, req + used, sizeof(req) - 1 - used, 0);
        if (n <= 0) break;
        used += n;
        req[used] = '\0';
        char *end = strstr(req, "\r\n\r\n");
        if (end) {
            char *cl = strstr(req, "Content-Length:");
            int need = cl ? atoi(cl + 15) : 0;
            if ((int)strlen(end + 4) >= need) break;
        }
    }
    if (used == 0) return;
    req[used] = '\0';

    char method[8] = "", path[100] = "";
    sscanf(req, "%7s %99s", method, path);
    char *body = strstr(req, "\r\n\r\n");
    body = body ? body + 4 : req + used;

    int post = strcmp(method, "POST") == 0;
    struct Session *se = findSession(req);
    struct Student st, saved;

    if (strcmp(path, "/style.css") == 0) {
        sendPage(c, "style.css", "text/css", NULL, NULL, 0);
    }
    else if (strcmp(path, "/register") == 0) {
        if (!post) formPage(c, "register.html", NULL, "");
        else if (!readStudent(body, &st))
            formPage(c, "register.html", "Invalid details!", "error");
        else if (findStudent(st.div, st.roll, &saved))
            formPage(c, "register.html", "This roll number is already registered!", "error");
        else {
            hashPassword(&st);
            FILE *fp = fopen(STUDENT_FILE, "a");
            if (fp == NULL)
                formPage(c, "register.html", "Error saving student!", "error");
            else {
                fprintf(fp, "%s|%s|%d|%s\n", st.name, st.div, st.roll, st.pass);
                fclose(fp);
                formPage(c, "login.html", "Registration successful! Now log in.", "ok");
            }
        }
    }
    else if (strcmp(path, "/login") == 0 && post) {
        int ok = readStudent(body, &st);
        if (ok) hashPassword(&st);

        if (!ok || !findStudent(st.div, st.roll, &saved) ||
            strcmp(st.name, saved.name) != 0 || strcmp(st.pass, saved.pass) != 0)
            formPage(c, "login.html", "Login failed! Check your details.", "error");
        else {
            se = newSession(&saved);       /* logged in: tracker can now run */
            printf("%s logged in - starting attendance tracker\n", saved.name);
            redirect(c, "/dashboard", se->id);
        }
    }
    else if (strcmp(path, "/") == 0 || strcmp(path, "/login") == 0) {
        formPage(c, "login.html", NULL, "");
    }
    else if (se == NULL) {                 /* everything below needs login */
        redirect(c, "/", NULL);
    }
    else if (strcmp(path, "/dashboard") == 0) {
        dashboard(c, se);
    }
    else if (strcmp(path, "/add") == 0 && post) {
        char subject[50], input[100];
        getField(body, "subject", subject, sizeof(subject));
        for (char *p = subject; *p; p++)
            if (*p == '|') *p = '/';       /* '|' would break the table file */
        sprintf(input, "1\n%s\n5\n", subject);      /* 1 = Add Subject */
        runTracker(se, input);
        pickMessage(se);
        redirect(c, "/dashboard", NULL);
    }
    else if (strcmp(path, "/mark") == 0 && post) {
        char choice[8], type[10], input[50];
        getField(body, "choice", choice, sizeof(choice));
        getField(body, "type", type, sizeof(type));
        /* 2 = Mark Present, 3 = Mark Absent */
        sprintf(input, "%d\n%d\n5\n",
                strcmp(type, "present") == 0 ? 2 : 3, atoi(choice));
        runTracker(se, input);
        pickMessage(se);
        redirect(c, "/dashboard", NULL);
    }
    else if (strcmp(path, "/logout") == 0 && post) {
        se->id[0] = '\0';
        redirect(c, "/", NULL);
    }
    else {
        redirect(c, "/", NULL);
    }
}

int main() {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    srand((unsigned)time(NULL));

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCKET) return 1;
#ifndef _WIN32
    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
#endif

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");   /* this computer only */

    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(server, 10) != 0) {
        printf("Port %d is busy. Close the other server window.\n", PORT);
        return 1;
    }
    printf("Attendrix is running. Open http://localhost:%d\n", PORT);
    printf("Keep this window open. Press Ctrl+C to stop.\n");
    fflush(stdout);

    /* Browsers open spare connections that stay silent, so wait with
       select() and serve whichever connection actually sends data.    */
    SOCKET waiting[MAX_WAITING];
    int n = 0;

    while (1) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(server, &set);
        SOCKET highest = server;
        for (int i = 0; i < n; i++) {
            FD_SET(waiting[i], &set);
            if (waiting[i] > highest) highest = waiting[i];
        }
        if (select((int)highest + 1, &set, NULL, NULL, NULL) <= 0) continue;

        for (int i = 0; i < n; i++) {
            if (FD_ISSET(waiting[i], &set)) {
                handle(waiting[i]);
                closesocket(waiting[i]);
                waiting[i--] = waiting[--n];
            }
        }
        if (FD_ISSET(server, &set)) {
            SOCKET c = accept(server, NULL, NULL);
            if (c == INVALID_SOCKET) continue;
            if (n == MAX_WAITING) {             /* drop the oldest one */
                closesocket(waiting[0]);
                waiting[0] = waiting[--n];
            }
            waiting[n++] = c;
        }
        fflush(stdout);
    }
}
