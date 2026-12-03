#include "protocols/ext-foreign-toplevel-list-v1-client-protocol.h"
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <stdbool.h>

#define TOPLEVEL_CHAR_LENGTH 192

struct client_state {
  struct wl_compositor *wl_compositor;
  struct wl_display *wl_display;
  struct wl_registry *wl_registry;
  struct ext_foreign_toplevel_list_v1 *toplevel_list;
};

struct toplevel_data {
  char title[TOPLEVEL_CHAR_LENGTH];
  char app_id[TOPLEVEL_CHAR_LENGTH];
  char identifier[TOPLEVEL_CHAR_LENGTH];
};
void record_end(char *identifier);

/*********************** SQLITE3 ***********************/
void record_data(struct toplevel_data *toplevel) {

  // query strings
  const char *CREATE_TABLE_TOPLEVELS =
    "CREATE TABLE IF NOT EXISTS toplevels (\n"
    "toplevels_id INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL,\n"
    "app_id TEXT NOT NULL,\n"
    "title TEXT NOT NULL,\n"
    "CONSTRAINT unq UNIQUE (app_id, title)\n"
    ")";
  const char *CREATE_TABLE_SESSIONS =
    "CREATE TABLE IF NOT EXISTS sessions (\n"
    "sessions_id INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL,\n"
    "wl_identifier TEXT NOT NULL,\n"
    "start_time DATETIME DEFAULT (datetime()),\n"
    "end_time DATETIME,\n"
    "duration INT GENERATED ALWAYS AS (unixepoch(end_time) - "
    "unixepoch(start_time)) VIRTUAL,\n"
    "toplevels_id INTEGER NOT NULL,\n"
    "FOREIGN KEY(toplevels_id) REFERENCES toplevels(toplevels_id)\n"
    ");";
  const char *INSERT_INTO_TOPLEVELS = "INSERT OR IGNORE INTO toplevels\n"
    "(app_id, title)\n"
    "VALUES(?, ?)";
  const char *INSERT_INTO_SESSIONS =
    "INSERT INTO sessions\n"
    "(wl_identifier, toplevels_id)\n"
    "VALUES(?, \n"
    "(SELECT toplevels_id FROM toplevels WHERE\n"
    "title = ?\n"
    "AND app_id = ?)\n"
    ")";

  const char *CHECK_EXISTING_WL_IDENTIFIER =
    "SELECT sessions_id FROM sessions\n"
    "WHERE wl_identifier = ? AND\n"
    "end_time IS NULL\n"
    "LIMIT 1";

  const char *UPDATE_END_EXISTING_WITH_SESSION_ID =
    "UPDATE OR IGNORE sessions\n"
    "SET end_time = datetime()\n"
    "WHERE sessions_id = ?";

  // TODO: check if theres's a running sessions with same wl_identifier
  // if so: end the session

  printf("%s\n", toplevel->title);
  // setup
  sqlite3 *db;
  char *zErrMsg = 0;
  int rc;
  sqlite3_stmt *stmt;

  rc = sqlite3_open("/home/nyp3r/Programming/toplevel-tracker/wayland/toplevel-record.db", &db);
  printf("opening toplevel-record.db\n");
  if (rc) {
    fprintf(stderr, "record_data(): Can't open database: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  printf("successfully opened toplevel-record.db\n");

  // query commands
  rc = sqlite3_exec(db, CREATE_TABLE_TOPLEVELS, NULL, NULL, &zErrMsg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Create table toplevels: Failed to execute: %s\n",
            sqlite3_errmsg(db));
    fprintf(stderr, "Error: %s\n", zErrMsg);
    sqlite3_free(zErrMsg);
    sqlite3_close(db);
    return;
  }

  rc = sqlite3_exec(db, CREATE_TABLE_SESSIONS, NULL, NULL, &zErrMsg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Create table sessions: Failed to execute: %s\n",
            sqlite3_errmsg(db));
    fprintf(stderr, "Error: %s\n", zErrMsg);
    sqlite3_free(zErrMsg);
    sqlite3_close(db);
    return;
  }

  rc = sqlite3_prepare_v2(db, CHECK_EXISTING_WL_IDENTIFIER, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(
      stderr,
      "Check existing wl_identifier: failed to prepare: %s\n",
      sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }

  sqlite3_bind_text(stmt, 1, toplevel->identifier, -1, SQLITE_STATIC);

  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW){
    int session_id = sqlite3_column_int(stmt, 0);

    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    sqlite3_finalize(stmt);

    // there's an existing wayland process running that changed title, end this session first
    rc = sqlite3_prepare_v2(db, UPDATE_END_EXISTING_WITH_SESSION_ID, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
      fprintf(stderr, "Insert toplevels: Update existing session end: Failed to prepare: %s\n",
              sqlite3_errmsg(db));
      sqlite3_close(db);
      return;
    }
    sqlite3_bind_int(stmt, 1, session_id);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
      fprintf(stderr, "Insert toplevels: Update existing session end: Failed to step: %s\n",
              sqlite3_errmsg(db));
      sqlite3_close(db);
      return;
    }
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    sqlite3_finalize(stmt);
  }

  rc = sqlite3_prepare_v2(db, INSERT_INTO_TOPLEVELS, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Insert toplevels: Failed to prepare: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  rc = sqlite3_bind_text(stmt, 1, toplevel->app_id, -1, SQLITE_STATIC);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Insert toplevels app_id: Failed to bind: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  rc = sqlite3_bind_text(stmt, 2, toplevel->title, -1, SQLITE_STATIC);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Insert toplevels title: Failed to bind: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  // printf("insert toplevels binding\n%s\n%s", toplevel->app_id,
  // toplevel->title);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    fprintf(stderr, "Insert toplevels: Failed to step: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  sqlite3_reset(stmt);
  sqlite3_clear_bindings(stmt);
  sqlite3_finalize(stmt);

  rc = sqlite3_prepare_v2(db, INSERT_INTO_SESSIONS, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Insert session: Failed to prepare: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  sqlite3_bind_text(stmt, 1, toplevel->identifier, -1, SQLITE_STATIC);
  sqlite3_bind_text(stmt, 2, toplevel->title, -1, SQLITE_STATIC);
  sqlite3_bind_text(stmt, 3, toplevel->app_id, -1, SQLITE_STATIC);
  // printf("insert sessions binding\n%s\n%s", toplevel->app_id,
  // toplevel->title);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    fprintf(stderr, "Insert session: Failed to step: %s\n", sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  sqlite3_reset(stmt);
  sqlite3_clear_bindings(stmt);
  sqlite3_finalize(stmt);

  sqlite3_close(db);
}

void record_end(char *identifier) {
  const char *UPDATE_SESSIONS_END = 
    "UPDATE OR IGNORE sessions\n"
    "SET end_time = datetime()\n"
    "WHERE wl_identifier = ?";
  sqlite3 *db;
  char *zErrMsg = 0;
  int rc;
  sqlite3_stmt *stmt;

  rc = sqlite3_open("/home/nyp3r/Programming/toplevel-tracker/wayland/toplevel-record.db", &db);
  if (rc) {
    fprintf(stderr, "Record_end(): Can't open database: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }

  rc = sqlite3_prepare_v2(db, UPDATE_SESSIONS_END, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "Update sessions end: Failed to prepare: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  sqlite3_bind_text(stmt, 1, identifier, -1, SQLITE_STATIC);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    fprintf(stderr, "Update sessions end: Failed to step: %s\n",
            sqlite3_errmsg(db));
    sqlite3_close(db);
    return;
  }
  sqlite3_reset(stmt);
  sqlite3_clear_bindings(stmt);
  sqlite3_finalize(stmt);

  sqlite3_close(db);
}

/*********************** handle events ***********************/
void closed(
    void *data,
    struct ext_foreign_toplevel_handle_v1 *ext_foreign_toplevel_handle_v1) {
  struct toplevel_data *toplevel = data;
  record_end(toplevel->identifier);
  free(data);
}
void done(
    void *data,
    struct ext_foreign_toplevel_handle_v1 *ext_foreign_toplevel_handle_v1) {
  struct toplevel_data *toplevel = data;
  record_data(toplevel);
  // printf("recorded data:\n%s\n%s\n%s\n\n",
  //  toplevel->title,
  //  toplevel->app_id,
  //  toplevel->identifier);
}
void title(
    void *data,
    struct ext_foreign_toplevel_handle_v1 *ext_foreign_toplevel_handle_v1,
    const char *title) {
  struct toplevel_data *toplevel = data;
  strncpy(toplevel->title, title, TOPLEVEL_CHAR_LENGTH);
}

void app_id(
    void *data,
    struct ext_foreign_toplevel_handle_v1 *ext_foreign_toplevel_handle_v1,
    const char *app_id) {
  struct toplevel_data *toplevel = data;
  strncpy(toplevel->app_id, app_id, TOPLEVEL_CHAR_LENGTH);
}

void identifier(
    void *data,
    struct ext_foreign_toplevel_handle_v1 *ext_foreign_toplevel_handle_v1,
    const char *identifier) {
  struct toplevel_data *toplevel = data;
  strncpy(toplevel->identifier, identifier, TOPLEVEL_CHAR_LENGTH);
}

/*********************** manager events ***********************/
void toplevel(void *data,
              struct ext_foreign_toplevel_list_v1 *ext_foreign_toplevel_list_v1,
              struct ext_foreign_toplevel_handle_v1 *toplevel) {
  static const struct ext_foreign_toplevel_handle_v1_listener

  toplevel_listener = {
    .title = title,
    .app_id = app_id,
    .closed = closed,
    .done = done,
    .identifier = identifier
  };

  struct toplevel_data *new_toplevel = malloc(
    sizeof(char) * TOPLEVEL_CHAR_LENGTH * 3
  );

  ext_foreign_toplevel_handle_v1_add_listener(
    toplevel,
    &toplevel_listener,
    new_toplevel
  );
}

void finished(
    void *data,
    struct ext_foreign_toplevel_list_v1 *ext_foreign_toplevel_list_v1) {}

/*********************** registry ***********************/
static const struct ext_foreign_toplevel_list_v1_listener
    toplevel_list_listener = {.toplevel = toplevel, .finished = finished};

static void registry_global(void *data, struct wl_registry *wl_registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
  struct client_state *state = data;
  if (strcmp(interface, wl_compositor_interface.name) == 0) {
    state->wl_compositor =
        wl_registry_bind(wl_registry, name, &wl_compositor_interface, 4);
  } else if (strcmp(interface, ext_foreign_toplevel_list_v1_interface.name) ==
             0) {
    state->toplevel_list = wl_registry_bind(
        wl_registry, name, &ext_foreign_toplevel_list_v1_interface, 1);
    ext_foreign_toplevel_list_v1_add_listener(state->toplevel_list,
                                              &toplevel_list_listener, state);
  }
}

static void registry_global_remove(void *data, struct wl_registry *wl_registry,
                                   uint32_t name) {}

static const struct wl_registry_listener wl_registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

// TODO: WIP
struct Message {
  int pid;
  int counter;
};

bool write_message(int pid, int value) {
  int shm_fd = shm_open("name", O_CREAT | O_RDWR, S_IRUSR | S_IWUSR);
  ftruncate(shm_fd, sizeof(struct Message));

  struct Message* msg_ptr = (struct Message*)mmap(NULL, sizeof(struct Message), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);

  msg_ptr->pid = pid;
  msg_ptr->counter = value;

  munmap(msg_ptr, sizeof(struct Message));

  close(shm_fd);

  return true;
}
// TODO:*********************************************/

/*********************** main ***********************/
int main(int argc, char *argv[]) {
  struct client_state state = {0};
  state.wl_display = wl_display_connect(NULL);
  state.wl_registry = wl_display_get_registry(state.wl_display);
  wl_registry_add_listener(state.wl_registry, &wl_registry_listener, &state);
  wl_display_roundtrip(state.wl_display);

  while (wl_display_dispatch(state.wl_display)) {
  }

  return 0;
}
