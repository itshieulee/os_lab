#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int valid_name(const char *name)
{
    int i;

    if (name[0] == '\0')
        return 0;

    for (i = 0; name[i] != '\0'; i++) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-'))
            return 0;
    }

    return 1;
}

int write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");

    if (file == NULL)
        return 0;

    if (fputs(text, file) == EOF) {
        fclose(file);
        return 0;
    }

    fclose(file);
    return 1;
}

void show_help(void)
{
    printf("Usage: cnew [options]\n");
    printf("Options:\n");
    printf("  --name <project-name>  Create a new C project with the given name (required).\n");
    printf("                         Name must contain only letters, numbers, and hyphens.\n");
    printf("  --with-git             Initialize the project as a Git repository with a .gitignore.\n");
    printf("  --help                 Display this help message.\n");
    printf("Example:\n");
    printf("  cnew --name my-project --with-git\n");
}

int create_project_files(const char *name)
{
    FILE *readme;

    const char *source =
        "#include <stdio.h>\n\n"
        "int main(void)\n"
        "{\n"
        "    printf(\"Hello, World!\\n\");\n"
        "    return 0;\n"
        "}\n";

    const char *makefile =
        "CC = gcc\n"
        "CFLAGS = -Wall -Wextra -std=c11\n\n"
        "all: program\n\n"
        "program: src/main.c\n"
        "\t$(CC) $(CFLAGS) -Iinclude src/main.c -o program\n\n"
        "clean:\n"
        "\trm -f program src/*.o\n";

    if (mkdir("src", 0755) != 0 || mkdir("include", 0755) != 0)
        return 0;

    if (!write_file("src/main.c", source))
        return 0;

    if (!write_file("Makefile", makefile))
        return 0;

    readme = fopen("README.md", "w");
    if (readme == NULL)
        return 0;

    fprintf(readme, "# %s\n", name);
    fclose(readme);

    return 1;
}

int verify_project(void)
{
    FILE *file;
    char line[100];

    printf("Running 'make all' to verify...\n");

    if (system("make all > /dev/null 2>&1") != 0) {
        fprintf(stderr, "Error: Project build failed. Check GCC and GNU Make.\n");
        return 0;
    }

    printf("Build successfully. Binary 'program' created.\n");

    if (system("./program > .cnew_output.txt 2>&1") != 0) {
        fprintf(stderr, "Error: Generated program failed to run.\n");
        return 0;
    }

    file = fopen(".cnew_output.txt", "r");
    if (file == NULL)
        return 0;

    if (fgets(line, sizeof(line), file) == NULL || strcmp(line, "Hello, World!\n") != 0) {
        fclose(file);
        remove(".cnew_output.txt");
        fprintf(stderr, "Error: Generated program output is incorrect.\n");
        return 0;
    }

    fclose(file);
    remove(".cnew_output.txt");
    printf("Output check successfully.\n");
    return 1;
}

int main(int argc, char *argv[])
{
    const char *name = NULL;
    int with_git = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            show_help();
            return 0;
        }

        if (strcmp(argv[i], "--name") == 0) {
            if (i + 1 >= argc || name != NULL) {
                fprintf(stderr, "Error: --name requires one project name.\n");
                return 1;
            }
            name = argv[++i];
        } else if (strcmp(argv[i], "--with-git") == 0) {
            with_git = 1;
        } else {
            fprintf(stderr, "Error: Unknown option '%s'. Use --help.\n", argv[i]);
            return 1;
        }
    }

    if (name == NULL) {
        fprintf(stderr, "Error: Project name is required. Use --name <project-name>.\n");
        return 1;
    }

    if (!valid_name(name)) {
        fprintf(stderr, "Error: Project name '%s' is invalid. Use only letters, numbers, and hyphens (e.g., my-project).\n", name);
        return 1;
    }

    if (with_git && system("git --version > /dev/null 2>&1") != 0) {
        fprintf(stderr, "Error: Git is not installed. Install it to use --with-git.\n");
        return 1;
    }

    if (mkdir(name, 0755) != 0) {
        if (errno == EEXIST)
            fprintf(stderr, "Error: Directory '%s' already exists.\n", name);
        else
            fprintf(stderr, "Error: Cannot create directory '%s'.\n", name);
        return 1;
    }

    if (chdir(name) != 0)
        return 1;

    if (!create_project_files(name))
        return 1;

    printf("Created C project '%s' with standard layout.\n", name);

    if (with_git) {
        if (system("git init -q . > /dev/null 2>&1") != 0) {
            fprintf(stderr, "Error: Git repository initialization failed.\n");
            return 1;
        }

        printf("Initialized Git repository.\n");

        if (!write_file(".gitignore", "*.o\nprogram\n"))
            return 1;

        printf("Added .gitignore for C projects.\n");
    }

    if (!verify_project())
        return 1;

    printf("Project setup complete.\n");
    return 0;
}
