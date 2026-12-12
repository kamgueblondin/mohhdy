/* Desktop file explorer model over the shared file library (mock VFS). */
#include "../../framework/unity.h"
#include "mockfs.h"
#include "shell_zip.h"
#include "shell_gzip.h"
#include "shell_tar.h"
#include "osui_files.h"
#include "lot154_arc.inc"

static osui_files_t F;
static osui_app_view_t V;

static void type(const char *s) { while (*s) osui_files_key(&F, *s++); }

static int row_has(const char *needle) {
    int r;
    osui_files_render(&F, &V);
    for (r = 0; r < OSUI_APP_ROWS; r++) if (strstr(V.rows[r], needle)) return r;
    return -1;
}

static void test_browse_and_breadcrumbs(void) {
    mfs_reset();
    mfs_add("/home/docs", 1, 0, 0);
    osui_files_open(&F, &mfs_io, "/");
    TEST_ASSERT_EQUAL_STRING("/", F.cwd);
    TEST_ASSERT_EQUAL(2, F.n);                       /* home, ro: dirs */
    TEST_ASSERT_EQUAL_STRING("home", F.ent[0].name);
    osui_files_key(&F, '\n');                        /* open home */
    TEST_ASSERT_EQUAL_STRING("/home", F.cwd);
    TEST_ASSERT_EQUAL_STRING("docs", F.ent[0].name);  /* dirs first */
    osui_files_key(&F, '\n');
    TEST_ASSERT_EQUAL_STRING("/home/docs", F.cwd);
    osui_files_render(&F, &V);
    TEST_ASSERT_EQUAL_STRING("/ > home > docs ", V.rows[0]);
    TEST_ASSERT(strstr(V.title, "/home/docs") != 0);
    osui_files_click(&F, 0, 5, 0);                   /* "home" segment */
    TEST_ASSERT_EQUAL_STRING("/home", F.cwd);
    osui_files_key(&F, '\b');                        /* parent */
    TEST_ASSERT_EQUAL_STRING("/", F.cwd);
    osui_files_click(&F, 0, 0, 0);
    TEST_ASSERT_EQUAL_STRING("/", F.cwd);
}

static void test_keyboard_selection_and_open_file(void) {
    mfs_reset();
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL(1, F.n);
    osui_files_key(&F, 31);
    osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL(0, F.sel);                     /* clamped */
    TEST_ASSERT_EQUAL(OSUI_FILES_OPEN, osui_files_key(&F, '\n'));
    TEST_ASSERT_EQUAL_STRING("/home/notes.txt", F.open_path);
    TEST_ASSERT(row_has("notes.txt") == 2);
    TEST_ASSERT_EQUAL(OSUI_APP_A_SEL, V.attr[2][0]);
    TEST_ASSERT(strstr(V.rows[2], "16") != 0);       /* size */
    /* double click opens too */
    TEST_ASSERT_EQUAL(OSUI_FILES_NONE, osui_files_click(&F, 2, 4, 0));
    TEST_ASSERT_EQUAL(OSUI_FILES_OPEN, osui_files_click(&F, 2, 4, 1));
    TEST_ASSERT_EQUAL(OSUI_FILES_CLOSE, osui_files_key(&F, 27));
}

/* Lot 46: the name column follows the window width; the default grid
 * keeps the old layout, a long name is cut with '~' and shown whole once
 * the window is wide enough */
static void test_columns_follow_window_width(void) {
    static const char longname[] = "rapport_annuel_de_production_et_de_maintenance_2026.txt";
    char path[96];
    mfs_reset();
    strcpy(path, "/home/"); strcat(path, longname);
    mfs_add(path, 0, "abc", 3);
    osui_files_open(&F, &mfs_io, "/home");
    osui_files_render(&F, &V);
    TEST_ASSERT_EQUAL_STRING("  Nom                                         Taille   Type", V.rows[1]);
    TEST_ASSERT(strstr(V.rows[3], longname) == 0);          /* cut at 46 columns */
    TEST_ASSERT_EQUAL('~', V.rows[3][44]);
    TEST_ASSERT_EQUAL(' ', V.rows[3][45]);
    TEST_ASSERT(strstr(V.rows[3], "fichier") != 0);
    TEST_ASSERT(strlen(V.rows[3]) <= OSUI_APP_COLS - 1);
    osui_files_set_view(&F, 30, 120);
    osui_files_render(&F, &V);
    TEST_ASSERT_EQUAL(89, (int)(strstr(V.rows[1], "Taille") - V.rows[1]));   /* 46 + 43 */
    TEST_ASSERT(strstr(V.rows[3], longname) != 0);          /* whole name */
    TEST_ASSERT_EQUAL('3', V.rows[3][89 + 7]);              /* size column moved too */
    TEST_ASSERT(strstr(V.rows[2], "notes.txt") != 0);          /* sorted: notes.txt first */
    osui_files_set_view(&F, 0, 0);                          /* restored: default layout */
    osui_files_render(&F, &V);
    TEST_ASSERT_EQUAL_STRING("  Nom                                         Taille   Type", V.rows[1]);
}

static void test_create_rename_copy_move_delete(void) {
    mfs_reset();
    osui_files_open(&F, &mfs_io, "/home");
    osui_files_key(&F, 'd'); type("docs"); osui_files_key(&F, '\n');
    TEST_ASSERT(mfs_find("/home/docs") >= 0);
    TEST_ASSERT_EQUAL_STRING("osui files mkdir ok /home/docs", F.log);
    TEST_ASSERT_EQUAL_STRING("docs", F.ent[F.sel].name);
    osui_files_key(&F, 'n'); type("a.txt"); osui_files_key(&F, '\n');
    TEST_ASSERT(mfs_find("/home/a.txt") >= 0);
    TEST_ASSERT_EQUAL_STRING("a.txt", F.ent[F.sel].name);
    /* existing name */
    osui_files_key(&F, 'n'); type("a.txt"); osui_files_key(&F, '\n');
    TEST_ASSERT(strstr(F.status, "existe deja") != 0);
    /* rename: the prompt starts with the current name */
    osui_files_key(&F, 'r');
    TEST_ASSERT_EQUAL_STRING("a.txt", F.input);
    osui_files_key(&F, '\b'); osui_files_key(&F, '\b'); osui_files_key(&F, '\b'); osui_files_key(&F, '\b');
    type("b.md"); osui_files_key(&F, '\n');
    TEST_ASSERT(mfs_find("/home/ab.md") >= 0);
    TEST_ASSERT_EQUAL_STRING("ab.md", F.ent[F.sel].name);
    /* copy into docs */
    osui_files_tool(&F, OSUI_FT_COPY);
    F.ilen = 0; F.input[0] = 0; type("docs"); osui_files_key(&F, '\n');
    TEST_ASSERT(mfs_find("/home/docs/ab.md") >= 0);
    /* move notes into docs */
    { int i; for (i = 0; i < F.n; i++) if (!strcmp(F.ent[i].name, "notes.txt")) F.sel = i; }
    osui_files_key(&F, 'm'); F.ilen = 0; F.input[0] = 0; type("/home/docs"); osui_files_key(&F, '\n');
    TEST_ASSERT(mfs_find("/home/docs/notes.txt") >= 0);
    TEST_ASSERT(mfs_find("/home/notes.txt") < 0);
    /* delete asks first; any key but o cancels */
    { int i; for (i = 0; i < F.n; i++) if (!strcmp(F.ent[i].name, "ab.md")) F.sel = i; }
    osui_files_key(&F, 0x14);
    TEST_ASSERT_EQUAL(OSUI_FILES_CONFIRM, F.mode);
    TEST_ASSERT(row_has("ab.md") >= 2);
    TEST_ASSERT(strstr(V.status, "Supprimer ab.md ?") != 0);
    osui_files_key(&F, 'n');
    TEST_ASSERT(mfs_find("/home/ab.md") >= 0);
    osui_files_key(&F, 0x14); osui_files_key(&F, 'o');
    TEST_ASSERT(mfs_find("/home/ab.md") < 0);
    TEST_ASSERT_EQUAL_STRING("osui files rm ok /home/ab.md", F.log);
    /* non-empty folder: error shown, nothing removed */
    { int i; for (i = 0; i < F.n; i++) if (!strcmp(F.ent[i].name, "docs")) F.sel = i; }
    osui_files_key(&F, 0x14); osui_files_key(&F, 'o');
    TEST_ASSERT(strstr(F.status, "repertoire non vide") != 0);
    TEST_ASSERT(mfs_find("/home/docs") >= 0);
}

static void test_read_only_and_info(void) {
    mfs_reset();
    osui_files_open(&F, &mfs_io, "/ro");
    osui_files_key(&F, 'd'); type("x"); osui_files_key(&F, '\n');
    TEST_ASSERT(strstr(F.status, "protege (initrd)") != 0);
    TEST_ASSERT_EQUAL_STRING("osui files mkdir error=protege (initrd) /ro/x", F.log);
    osui_files_key(&F, 0x14); osui_files_key(&F, 'o');
    TEST_ASSERT(mfs_find("/ro/readme.txt") >= 0);
    osui_files_key(&F, 'i');
    TEST_ASSERT_EQUAL_STRING("/ro/readme.txt  fichier 14 octets", F.status);
    /* prompt Escape cancels */
    osui_files_key(&F, 'n'); type("zz"); osui_files_key(&F, 27);
    TEST_ASSERT_EQUAL(OSUI_FILES_BROWSE, F.mode);
    TEST_ASSERT(mfs_find("/ro/zz") < 0);
}

static void test_toolbar_hit(void) {
    TEST_ASSERT_EQUAL(0, osui_app_tool_hit(osui_files_toolbar, 1));
    TEST_ASSERT_EQUAL(-1, osui_app_tool_hit(osui_files_toolbar, 6));
    TEST_ASSERT_EQUAL(1, osui_app_tool_hit(osui_files_toolbar, 10));
    TEST_ASSERT_EQUAL(OSUI_FT_INFO, osui_app_tool_hit(osui_files_toolbar, (int)(strstr(osui_files_toolbar, "Infos") - osui_files_toolbar)));
}

/* Lot 153: [Zip] / z runs the shell's gzip, then gunzip on the .gz */
static void test_zip_and_unzip(void) {
    char back[64];
    mfs_reset();
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("notes.txt", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("gzip ok notes.txt.gz 16 -> 41 octets (-156%)", F.status);
    TEST_ASSERT_EQUAL_STRING("osui files gzip ok notes.txt.gz 16 -> 41 octets (-156%)", F.log);
    TEST_ASSERT_EQUAL(1, F.n);
    TEST_ASSERT_EQUAL_STRING("notes.txt.gz", F.ent[F.sel].name);
    TEST_ASSERT(row_has("notes.txt.gz") >= 2);
    /* the toolbar button does the same: back to the text */
    TEST_ASSERT_EQUAL(OSUI_FILES_NONE, osui_files_tool(&F, OSUI_FT_ZIP));
    TEST_ASSERT_EQUAL_STRING("gunzip ok notes.txt 16 octets", F.status);
    TEST_ASSERT_EQUAL_STRING("notes.txt", F.ent[F.sel].name);
    TEST_ASSERT_EQUAL(16, fsops_read(&mfs_io, "/home/notes.txt", back, 64));
    TEST_ASSERT(memcmp(back, "ligne 1\nligne 2\n", 16) == 0);
}

static void test_zip_errors(void) {
    mfs_reset();
    mfs_add("/home/sub", 1, 0, 0);
    mfs_add("/home/bad.gz", 0, "nope", 4);
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("sub", F.ent[F.sel].name);
    osui_files_key(&F, 31);                         /* down: bad.gz */
    TEST_ASSERT_EQUAL_STRING("bad.gz", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("gunzip: bad.gz: pas au format gzip", F.status);
    TEST_ASSERT(mfs_find("/home/bad.gz") >= 0);
    /* the read only initrd */
    osui_files_open(&F, &mfs_io, "/ro");
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("gzip: readme.txt.gz: protege (initrd)", F.status);
    TEST_ASSERT_EQUAL(OSUI_FT_ZIP, osui_app_tool_hit(osui_files_toolbar, (int)(strstr(osui_files_toolbar, "Zip") - osui_files_toolbar)));
    /* a directory archive that exists already */
    mfs_reset();
    mfs_add("/home/sub", 1, 0, 0);
    mfs_add("/home/sub.tar.gz", 0, "x", 1);
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("sub", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("tar: sub.tar.gz: existe deja", F.status);
    TEST_ASSERT_EQUAL_STRING("sub", F.ent[F.sel].name);
}

/* z on a directory: D.tar.gz (the shell's tar -czf); z on the archive
 * after D is gone: D comes back (tar -xf) and is selected */
static void test_zip_directory_with_tar(void) {
    char back[64];
    mfs_reset();
    mfs_add("/home/sub", 1, 0, 0);
    mfs_add("/home/sub/a.txt", 0, "alpha\n", 6);
    mfs_add("/home/sub/deep", 1, 0, 0);
    mfs_add("/home/sub/deep/b.txt", 0, "beta\n", 5);
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("sub", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "tar ok sub.tar.gz 4 entrees ", 28));
    TEST_ASSERT_NOT_NULL(strstr(F.status, "(tar 4096)"));
    TEST_ASSERT_EQUAL(0, strncmp(F.log, "osui files tar ok sub.tar.gz 4 entrees ", 39));
    TEST_ASSERT_EQUAL_STRING("sub.tar.gz", F.ent[F.sel].name);
    TEST_ASSERT(mfs_find("/home/sub/deep/b.txt") >= 0);   /* the source stays */
    /* remove the directory, then extract it again from the archive */
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/sub/deep/b.txt"));
    TEST_ASSERT_EQUAL(0, fsops_rmdir(&mfs_io, "/home/sub/deep"));
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/sub/a.txt"));
    TEST_ASSERT_EQUAL(0, fsops_rmdir(&mfs_io, "/home/sub"));
    (void)osui_files_refresh(&F);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("tar ok 4 entrees extraites dans /home", F.status);
    TEST_ASSERT_EQUAL_STRING("osui files tar ok 4 entrees extraites dans /home", F.log);
    TEST_ASSERT_EQUAL_STRING("sub", F.ent[F.sel].name);
    TEST_ASSERT_EQUAL(5, fsops_read(&mfs_io, "/home/sub/deep/b.txt", back, 64));
    TEST_ASSERT(memcmp(back, "beta\n", 5) == 0);
    /* a second extraction refuses to overwrite (down twice: notes.txt,
     * then the archive) */
    osui_files_key(&F, 31);
    osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL_STRING("sub.tar.gz", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("tar: sub/deep/b.txt: existe deja", F.status);
}

static void z_sink(const char *s) { (void)s; }

/* z on a .zip: the shell's unzip into the explorer's directory */
static void test_zip_unzips_archive(void) {
    char args[2][128] = {"dd.zip", "dd"};
    char back[16];
    mfs_reset();
    mfs_add("/home/dd", 1, 0, 0);
    mfs_add("/home/dd/f.txt", 0, "fichier\n", 8);
    TEST_ASSERT_EQUAL(0, shzip_run(&mfs_io, "/home", SHZIP_ZIP, args, 2, z_sink, z_sink));
    TEST_ASSERT_EQUAL(0, fsops_rm(&mfs_io, "/home/dd/f.txt"));
    TEST_ASSERT_EQUAL(0, fsops_rmdir(&mfs_io, "/home/dd"));
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("dd.zip", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("unzip ok 2 entrees extraites dans /home", F.status);
    TEST_ASSERT_EQUAL_STRING("osui files unzip ok 2 entrees extraites dans /home", F.log);
    TEST_ASSERT_EQUAL_STRING("dd", F.ent[F.sel].name);
    TEST_ASSERT_EQUAL(8, fsops_read(&mfs_io, "/home/dd/f.txt", back, 16));
    /* a second time (down: dd/, then dd.zip): nothing overwritten */
    osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL_STRING("dd.zip", F.ent[F.sel].name);
    osui_files_key(&F, 'z');
    TEST_ASSERT_EQUAL_STRING("unzip: dd/f.txt: existe deja", F.status);
}


static void select_by_name(const char *name) {
    int guard = 0;
    while (F.sel > 0 && guard++ < 64) osui_files_key(&F, 30);     /* up to the top */
    guard = 0;
    while (strcmp(F.ent[F.sel].name, name) != 0 && guard++ < 64) osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL_STRING(name, F.ent[F.sel].name);
}

/* Lot 154: i on an archive appends the summary of the shell's own
 * listing (tar -tf, unzip -l, gzip -l); a plain file keeps the Lot 153
 * line and a damaged archive shows the error line */
static void test_info_lists_archives(void) {
    char args[2][128] = {"dd.zip", "dd"};
    char gz[1][128] = {"n.txt"};
    mfs_reset();
    mfs_add("/home/dd", 1, 0, 0);
    mfs_add("/home/dd/f.txt", 0, "fichier\n", 8);
    mfs_add("/home/n.txt", 0, "notes notes\n", 12);
    mfs_add("/home/x.tgz", 0, "not a tar", 9);
    TEST_ASSERT_EQUAL(0, shzip_run(&mfs_io, "/home", SHZIP_ZIP, args, 2, z_sink, z_sink));
    TEST_ASSERT_EQUAL(0, shz_run(&mfs_io, "/home", SHZ_GZIP, gz, 1, z_sink, z_sink));
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL_STRING("dd", F.ent[F.sel].name);
    osui_files_key(&F, 'z');                       /* dd -> dd.tar.gz */
    TEST_ASSERT_EQUAL_STRING("dd.tar.gz", F.ent[F.sel].name);
    osui_files_key(&F, 'i');
    TEST_ASSERT_EQUAL(0, strncmp(F.log, "osui files info /home/dd.tar.gz  fichier ", 41));
    TEST_ASSERT_NOT_NULL(strstr(F.log, " | tar ok 2 entrees (gzip)"));
    TEST_ASSERT_NOT_NULL(strstr(F.status, " | tar ok"));
    select_by_name("dd.zip");
    osui_files_key(&F, 'i');
    TEST_ASSERT_NOT_NULL(strstr(F.log, "/home/dd.zip  fichier "));
    TEST_ASSERT_NOT_NULL(strstr(F.log, " | unzip ok 2 entrees"));
    select_by_name("n.txt.gz");
    osui_files_key(&F, 'i');
    TEST_ASSERT_NOT_NULL(strstr(F.log, " | gzip ok "));
    TEST_ASSERT_NOT_NULL(strstr(F.log, "nom n.txt"));
    select_by_name("x.tgz");
    osui_files_key(&F, 'i');
    TEST_ASSERT_NOT_NULL(strstr(F.log, "/home/x.tgz  fichier 9 octets | tar: "));
    select_by_name("dd");
    osui_files_key(&F, 'i');
    TEST_ASSERT_EQUAL_STRING("/home/dd  dossier", F.status);
}


/* Lot 154: Enter on an archive lists its members in the window; Enter
 * extracts one with the shell's checks, p previews, Backspace leaves */
static void arc_tree(void) {
    char args[2][128] = {"dd.zip", "dd"};
    char targs[3][128] = {"-czf", "dd.tgz", "dd"};
    mfs_reset();
    mfs_add("/home/dd", 1, 0, 0);
    mfs_add("/home/dd/f.txt", 0, "fichier\nligne 2\n", 16);
    mfs_add("/home/dd/sub", 1, 0, 0);
    mfs_add("/home/dd/sub/g.txt", 0, "gee\n", 4);
    TEST_ASSERT_EQUAL(0, shzip_run(&mfs_io, "/home", SHZIP_ZIP, args, 2, z_sink, z_sink));
    TEST_ASSERT_EQUAL(0, sht_run(&mfs_io, "/home", targs, 3, z_sink, z_sink));
    mfs_add("/home/out", 1, 0, 0);
    mfs_add("/home/bad.zip", 0, "PK not really", 13);
}

static void test_browse_tar_archive(void) {
    osui_app_view_t v;
    int i, found = 0;
    arc_tree();
    osui_files_open(&F, &mfs_io, "/home");
    select_by_name("dd.tgz");
    TEST_ASSERT_EQUAL(OSUI_FILES_NONE, osui_files_key(&F, '\n'));
    TEST_ASSERT_EQUAL(OSUI_FILES_ARCHIVE, F.mode);
    TEST_ASSERT_EQUAL(OSUI_ARC_TAR, F.arc_kind);
    TEST_ASSERT_EQUAL_STRING("/home/dd.tgz", F.arc);
    TEST_ASSERT_EQUAL(4, F.n);
    TEST_ASSERT_EQUAL(4, F.arc_total);
    TEST_ASSERT_EQUAL_STRING("osui files arc open /home/dd.tgz 4 membres", F.log);
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "archive: 4 membres, Entree extrait", 34));
    TEST_ASSERT_EQUAL_STRING("dd", F.aname[0]);
    TEST_ASSERT_EQUAL(OS_DIRENT_DIR, F.ent[0].flags);
    for (i = 0; i < F.n; i++) if (strcmp(F.aname[i], "dd/f.txt") == 0) { found = 1; TEST_ASSERT_EQUAL(16, F.ent[i].size); }
    TEST_ASSERT_TRUE(found);
    /* the window shows the members and the archive as the last crumb */
    osui_files_render(&F, &v);
    TEST_ASSERT_EQUAL_STRING("Fichiers - /home/dd.tgz", v.title);
    TEST_ASSERT_NOT_NULL(strstr(v.rows[0], "> home > [dd.tgz]"));
    TEST_ASSERT_EQUAL(0, strncmp(v.rows[2], "+ dd/", 5));
    /* dd/f.txt: preview, info, then extraction into the current directory */
    while (strcmp(F.aname[F.sel], "dd/f.txt") != 0) osui_files_key(&F, 31);
    osui_files_key(&F, 'p');
    TEST_ASSERT_EQUAL_STRING("dd/f.txt: fichier", F.status);
    TEST_ASSERT_EQUAL_STRING("osui files arc view dd/f.txt fichier", F.log);
    osui_files_key(&F, 'i');
    TEST_ASSERT_EQUAL_STRING("dd/f.txt  fichier 16 octets (archive)", F.status);
    /* the member exists in /home: the shell's tar refuses */
    osui_files_key(&F, '\n');
    TEST_ASSERT_EQUAL_STRING("tar: dd/f.txt: existe deja", F.status);
    TEST_ASSERT_EQUAL_STRING("osui files arc refused dd/f.txt | tar: dd/f.txt: existe deja", F.log);
    /* leave, go to /home/out, open ../dd.tgz there and extract dd/sub */
    osui_files_key(&F, '\b');
    TEST_ASSERT_EQUAL(OSUI_FILES_BROWSE, F.mode);
    TEST_ASSERT_EQUAL_STRING("dd.tgz", F.ent[F.sel].name);
    TEST_ASSERT_EQUAL_STRING("osui files arc close /home/dd.tgz", F.log);
    TEST_ASSERT_EQUAL(0, osui_files_cd(&F, "/home/out"));
    TEST_ASSERT_EQUAL(0, osui_files_arc_open(&F, "../dd.tgz"));
    while (strcmp(F.aname[F.sel], "dd/sub") != 0) osui_files_key(&F, 31);
    osui_files_key(&F, 'e');
    TEST_ASSERT_EQUAL_STRING("tar ok 2 entrees extraites dans /home/out", F.status);
    TEST_ASSERT_TRUE(mfs_find("/home/out/dd/sub/g.txt") >= 0);
    TEST_ASSERT_TRUE(mfs_find("/home/out/dd/f.txt") < 0);
    /* Escape leaves the archive, not the window */
    TEST_ASSERT_EQUAL(OSUI_FILES_NONE, osui_files_key(&F, 27));
    TEST_ASSERT_EQUAL(OSUI_FILES_BROWSE, F.mode);
    TEST_ASSERT_EQUAL(1, F.active);
}

static void test_browse_zip_archive(void) {
    arc_tree();
    osui_files_open(&F, &mfs_io, "/home/out");
    TEST_ASSERT_EQUAL(0, osui_files_arc_open(&F, "/home/dd.zip"));
    TEST_ASSERT_EQUAL(OSUI_ARC_ZIP, F.arc_kind);
    TEST_ASSERT_EQUAL(4, F.n);
    /* a zip directory with content: the directory and what lies under it */
    while (strcmp(F.aname[F.sel], "dd/sub") != 0) osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL(OS_DIRENT_DIR, F.ent[F.sel].flags);
    osui_files_key(&F, '\n');
    TEST_ASSERT_EQUAL_STRING("unzip ok 2 entrees extraites dans /home/out", F.status);
    TEST_ASSERT_TRUE(mfs_find("/home/out/dd/sub/g.txt") >= 0);
    osui_files_key(&F, 0x12);   /* Home */
    while (strcmp(F.aname[F.sel], "dd/f.txt") != 0) osui_files_key(&F, 31);
    osui_files_key(&F, 'p');
    TEST_ASSERT_EQUAL_STRING("dd/f.txt: fichier", F.status);
    /* toolbar inside an archive: Info works, the others ask to leave */
    osui_files_tool(&F, OSUI_FT_INFO);
    TEST_ASSERT_EQUAL_STRING("dd/f.txt  fichier 16 octets (archive)", F.status);
    osui_files_tool(&F, OSUI_FT_NEWDIR);
    TEST_ASSERT_EQUAL(OSUI_FILES_ARCHIVE, F.mode);
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "dans une archive", 16));
    osui_files_tool(&F, OSUI_FT_OPEN);
    TEST_ASSERT_EQUAL_STRING("unzip ok 1 entree extraite dans /home/out", F.status);
    /* a click on the breadcrumb leaves the archive */
    osui_files_click(&F, 0, 3, 0);
    TEST_ASSERT_EQUAL(OSUI_FILES_BROWSE, F.mode);
}

static void test_browse_errors(void) {
    arc_tree();
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL(1, osui_files_arc_open(&F, "bad.zip"));
    TEST_ASSERT_EQUAL(OSUI_FILES_BROWSE, F.mode);
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "unzip: ", 7));
    TEST_ASSERT_EQUAL(0, strncmp(F.log, "osui files arc error unzip: ", 28));
    TEST_ASSERT_EQUAL(1, osui_files_arc_open(&F, "dd"));
    TEST_ASSERT_EQUAL_STRING("pas une archive: dd", F.status);
    TEST_ASSERT_EQUAL(OSUI_ARC_TAR, osui_files_arc_kind("a.tar"));
    TEST_ASSERT_EQUAL(OSUI_ARC_TAR, osui_files_arc_kind("a.tar.gz"));
    TEST_ASSERT_EQUAL(OSUI_ARC_TAR, osui_files_arc_kind("a.tgz"));
    TEST_ASSERT_EQUAL(OSUI_ARC_ZIP, osui_files_arc_kind("a.zip"));
    TEST_ASSERT_EQUAL(OSUI_ARC_NONE, osui_files_arc_kind(".zip"));
    TEST_ASSERT_EQUAL(OSUI_ARC_NONE, osui_files_arc_kind("a.gz"));
    /* Enter on a plain file still opens it */
    select_by_name("dd.zip");
    osui_files_key(&F, 31);
    if (strcmp(F.ent[F.sel].name, "dd.tgz") == 0) osui_files_key(&F, 31);
    TEST_ASSERT_EQUAL(OSUI_ARC_NONE, osui_files_arc_kind(F.ent[F.sel].name));
    TEST_ASSERT_EQUAL(OS_DIRENT_DIR == F.ent[F.sel].flags ? OSUI_FILES_NONE : OSUI_FILES_OPEN, osui_files_key(&F, '\n'));
}


/* Lot 154: Suppr then o removes a member from the archive (tar --delete,
 * zip -d); another key cancels */
static void test_browse_delete_member(void) {
    arc_tree();
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL(0, osui_files_arc_open(&F, "dd.tgz"));
    while (strcmp(F.aname[F.sel], "dd/f.txt") != 0) osui_files_key(&F, 31);
    osui_files_key(&F, 0x14);
    TEST_ASSERT_EQUAL_STRING("Supprimer de l'archive dd/f.txt ? o = oui", F.status);
    osui_files_key(&F, 'n');
    TEST_ASSERT_EQUAL_STRING("suppression annulee", F.status);
    TEST_ASSERT_EQUAL(4, F.n);
    osui_files_key(&F, 0x14);
    osui_files_key(&F, 'o');
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "tar ok dd.tgz -1 entree, 3 restantes ", 37));
    TEST_ASSERT_EQUAL(0, strncmp(F.log, "osui files arc delete dd/f.txt | tar ok dd.tgz -1 entree", 56));
    TEST_ASSERT_EQUAL(3, F.n);
    TEST_ASSERT_EQUAL(OSUI_FILES_ARCHIVE, F.mode);
    /* zip: a directory goes with its content (toolbar [Suppr]) */
    osui_files_key(&F, 27);
    TEST_ASSERT_EQUAL(0, osui_files_arc_open(&F, "dd.zip"));
    while (strcmp(F.aname[F.sel], "dd/sub") != 0) osui_files_key(&F, 31);
    osui_files_tool(&F, OSUI_FT_DELETE);
    osui_files_key(&F, 'o');
    TEST_ASSERT_EQUAL(0, strncmp(F.status, "zip ok dd.zip -2 entrees, 2 restantes ", 38));
    TEST_ASSERT_EQUAL(2, F.n);
    TEST_ASSERT_EQUAL_STRING("dd", F.aname[0]);
    TEST_ASSERT_EQUAL_STRING("dd/f.txt", F.aname[1]);
    /* dd with its content would empty the archive: the shell refuses */
    osui_files_key(&F, 0x12);
    osui_files_key(&F, 0x14);
    osui_files_key(&F, 'o');
    TEST_ASSERT_EQUAL_STRING("zip: /home/dd.zip: l'archive serait vide (supprimer le fichier)", F.status);
    TEST_ASSERT_EQUAL(2, F.n);
    TEST_ASSERT_EQUAL(0, strncmp(F.log, "osui files arc refused ", 23));
}


/* Lot 154: links in a Python pax archive (lot154_arc.inc): the symbolic
 * link is listed as a link and refused, the hard link is a file member */
static void test_browse_links(void) {
    osui_app_view_t v;
    int i, sl = -1, hl = -1;
    (void)GNU_TGZ;
    (void)ZIP64_ZIP;
    mfs_reset();
    mfs_add("/home/p.tgz", 0, (const char *)PAX_TGZ, (int)sizeof(PAX_TGZ));
    osui_files_open(&F, &mfs_io, "/home");
    TEST_ASSERT_EQUAL(0, osui_files_arc_open(&F, "p.tgz"));
    TEST_ASSERT_EQUAL(5, F.n);
    TEST_ASSERT_EQUAL(5, F.arc_total);
    TEST_ASSERT_NULL(strstr(F.status, "affiches"));
    for (i = 0; i < F.n; i++) {
        if (strcmp(F.aname[i], "m154/s") == 0) sl = i;
        if (strcmp(F.aname[i], "m154/h") == 0) hl = i;
    }
    TEST_ASSERT_TRUE(sl >= 0 && hl >= 0);
    TEST_ASSERT_EQUAL(1, F.alink[sl]);
    TEST_ASSERT_EQUAL(0, F.alink[hl]);
    F.sel = sl;
    osui_files_render(&F, &v);
    TEST_ASSERT_NOT_NULL(strstr(v.rows[2 + sl], "   lien"));
    osui_files_key(&F, '\n');
    TEST_ASSERT_EQUAL_STRING("lien symbolique: le VFS n'en a pas, ignore: m154/s", F.status);
    osui_files_key(&F, 'p');
    TEST_ASSERT_EQUAL_STRING("pas un fichier: m154/s", F.status);
    /* the hard link alone: tar copies the bytes of its target, which
     * comes earlier in the archive */
    F.sel = hl;
    osui_files_key(&F, '\n');
    TEST_ASSERT_EQUAL_STRING("tar ok 1 entree extraite dans /home", F.status);
    TEST_ASSERT_EQUAL(10, fsops_read(&mfs_io, "/home/m154/h", F.input, (int)sizeof(F.input)));
    TEST_ASSERT_EQUAL(0, memcmp(F.input, "alpha 154\n", 10));
}

int main(void) {
    unity_init();
    RUN_TEST(test_browse_and_breadcrumbs);
    RUN_TEST(test_keyboard_selection_and_open_file);
    RUN_TEST(test_create_rename_copy_move_delete);
    RUN_TEST(test_read_only_and_info);
    RUN_TEST(test_toolbar_hit);
    RUN_TEST(test_columns_follow_window_width);
    RUN_TEST(test_zip_and_unzip);
    RUN_TEST(test_zip_errors);
    RUN_TEST(test_zip_directory_with_tar);
    RUN_TEST(test_zip_unzips_archive);
    RUN_TEST(test_info_lists_archives);
    RUN_TEST(test_browse_tar_archive);
    RUN_TEST(test_browse_zip_archive);
    RUN_TEST(test_browse_errors);
    RUN_TEST(test_browse_delete_member);
    RUN_TEST(test_browse_links);
    unity_print_results();
    unity_cleanup();
    return (unity_stats.tests_failed == 0) ? 0 : 1;
}
