/* Favorites and the download queue. Both are lists of app ids, so they still match after the app list reloads.
   Favorites are saved on the card; the queue lasts until Depanneur is closed. Included once by main.c. */
#define LIST_MAX 100
typedef struct { char id[LIST_MAX][40]; int n; } IdList;
static IdList favs, queue;

static int list_find(const IdList *l, const char *id)
{
    for (int i = 0; i < l->n; i++) if (!strcmp(l->id[i], id)) return i;
    return -1;
}
static void list_remove(IdList *l, const char *id)
{
    int i = list_find(l, id); if (i < 0) return;
    memmove(l->id[i], l->id[i + 1], (size_t)(l->n - i - 1) * sizeof l->id[0]); l->n--;
}
/* Adds the id, or takes it off if it is there. False if the list is full. */
static bool list_toggle(IdList *l, const char *id)
{
    if (list_find(l, id) >= 0) { list_remove(l, id); return true; }
    if (l->n >= LIST_MAX) return false;
    snprintf(l->id[l->n++], sizeof l->id[0], "%s", id);
    return true;
}
/* How many apps on a list are in the app list right now. */
static int list_count(const IdList *l)
{
    int n = 0;
    for (int i = 0; i < napps; i++) if (list_find(l, apps[i].id) >= 0) n++;
    return n;
}
static void favs_load(void)
{
    favs.n = 0;
    FILE *f = fopen(P_FAVS, "r"); if (!f) return;
    char id[40];
    while (favs.n < LIST_MAX && fscanf(f, "%39s", id) == 1) if (list_find(&favs, id) < 0) list_toggle(&favs, id);
    fclose(f);
}
static void favs_save(void)
{
    FILE *f = fopen(P_FAVS, "w"); if (!f) return;
    for (int i = 0; i < favs.n; i++) fprintf(f, "%s\n", favs.id[i]);
    fclose(f);
}
