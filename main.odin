package main

import "vendor:ENet"
import "core:math"
import "core:strconv"
import "core:c"
import "core:fmt"
import "core:time"
import "core:time/datetime"
import "core:strings"

import rl "vendor:raylib"
import sql "shared:sqlite3"
import sql_addons "shared:sqlite3/addons"

state := struct {
  screen_width: c.int,
  screen_height: c.int,
}{
  screen_width = 800,
  screen_height = 500,
}


Session :: struct {
  wl_identifier: string `sqlite: "wl_identifier"`,
  app_id: string `sqlite: "app_id"`,
  title: string `sqlite: "title"`,
  start_time: datetime.DateTime `sqlite:"start_time"`,
  end_time: datetime.DateTime `sqlite:"end_time"`,
  duration: int `sqlite:"duration"`,
}

main :: proc() {
  sql_addons.config.log_level = .Info
  sql_addons.config.extra_runtime_checks = true

  db: ^sql.Connection
  if rc := sql.open("toplevel-record.db", &db); rc != .Ok {
    fmt.panicf("failed to open database. result code {}", rc)
  }
  fmt.println("connected to database")
  defer {
    sql.close(db)
  fmt.println("database connection closed")
  }

  stmt: ^sql.Statement

  sessions: [dynamic]Session

  // 
  SELECT_DAILY_TIMELINE :: cstring(
    "SELECT app_id, title, datetime(start_time, 'localtime') AS start_time, datetime(end_time, 'localtime') AS start_time, duration FROM " +
    "(sessions JOIN toplevels USING(toplevels_id)) " +
    "WHERE datetime(start_time, 'localtime') > datetime(datetime('now', 'localtime'), 'start of day') " +
    "AND NOT end_time IS NULL " +
    "ORDER BY start_time " +
    "LIMIT 500"
  )
  fmt.println(SELECT_DAILY_TIMELINE)

  if rc := sql.prepare_v2(db, SELECT_DAILY_TIMELINE, c.int(len(SELECT_DAILY_TIMELINE)), &stmt, nil);
  rc != .Ok {
    fmt.panicf("failed to prepare query. result code {}", rc)
  }

  new: string
  for sql.step(stmt) == .Row {
    app_id_temp := sql.column_text(stmt, 0)
    title_temp := sql.column_text(stmt, 1)
    start_time_temp := string(sql.column_text(stmt, 2))
    end_time_temp := string(sql.column_text(stmt, 3))
    defer {
      delete(app_id_temp)
      delete(title_temp)
      delete(start_time_temp)
      delete(end_time_temp)
    }

    append(&sessions, 
      {
        app_id = strings.clone_from_cstring(app_id_temp),
        title = strings.clone_from_cstring(title_temp),
        start_time = string_to_datetime(start_time_temp),
        end_time = string_to_datetime(end_time_temp),
        duration = int(sql.column_int(stmt, 4))
      }
    )
  }
  fmt.println(len(sessions))

  rl.InitWindow(state.screen_width, state.screen_height, "toplevel-tracker GUI")
  defer rl.CloseWindow()
  rl.SetTargetFPS(165)
  padding: f32 = 100
  period_hours := 24
  pixels_per_second := f32(state.screen_width - c.int(padding)*2) / f32(period_hours*60*60)
  colors: []rl.Color = {rl.ORANGE, rl.RED, rl.PURPLE, rl.BLUE, rl.GREEN, rl.YELLOW}
  rects := ui_section_rectangles(30, {1, 2, 2, 1, 2, 1}, {100, 40, 80, 40, 150, 40})

  delta: f32
  for !rl.WindowShouldClose() {
    delta = rl.GetFrameTime()


    rl.BeginDrawing()
    rl.ClearBackground(rl.BLACK)

    for rect in rects {
      rl.DrawRectangleRec(rect, rl.ORANGE)
    }

    for i, colors_i, last_end_time: int; i < len(sessions); i += 1 {
      start_time_seconds := time_to_seconds(sessions[i].start_time)
      // start_time_seconds -= (24-period_hours) * 60 * 60

      colors_i += 1

      if colors_i >= len(colors) do colors_i = 0

      if start_time_seconds < last_end_time {
        rl.DrawRectangleRec(
          {
            padding + f32(start_time_seconds) * pixels_per_second,
            padding + 30 + 200,
            f32(sessions[i].duration) * pixels_per_second,
            20,
          },
          colors[colors_i]
        )
      }
      else {
        rl.DrawRectangleRec(
          {
            padding + f32(start_time_seconds) * pixels_per_second,
            padding + 200,
            f32(sessions[i].duration) * pixels_per_second,
            20,
          },
          colors[colors_i]
        )
      }

      last_end_time = int(time_to_seconds(sessions[i].end_time))
    }

    rl.EndDrawing()
  }
}

string_to_datetime :: proc(datetime_str: string) -> datetime.DateTime{
  year, ok_year := strconv.parse_int(datetime_str[:4])
  assert(ok_year)

  month, ok_month := strconv.parse_int(datetime_str[5:7])
  assert(ok_month)

  day, ok_day := strconv.parse_int(datetime_str[8:10])
  assert(ok_day)

  hour, ok_hour := strconv.parse_int(datetime_str[11:13])
  assert(ok_hour)

  minute, ok_minute := strconv.parse_int(datetime_str[14:16])
  assert(ok_minute)

  second, ok_second := strconv.parse_int(datetime_str[17:19])
  assert(ok_second)

  return datetime.DateTime{
    year = i64(year),
    month= i8(month),
    day = i8(day),
    hour = i8(hour),
    minute = i8(minute),
    second = i8(second),
  }
}

time_to_seconds :: proc(time: datetime.DateTime) -> int {
  return int(time.second) + int(time.minute) * 60 + int(time.hour) * 60 * 60
}

ui_section_rectangles :: proc(
  element_height: f32,
  row_numbers: [$ELEMENT_COUNT]u8,
  widths: [ELEMENT_COUNT]f32,
  max_horizontal_margin: f32 = -1, // make into gap
  vertical_margin: f32 = 20,
  scatter_evenly: bool = true,
) -> (rects: [ELEMENT_COUNT]rl.Rectangle) {
  // FIX:

  last_row: u8 = 0

  for i in 0..<ELEMENT_COUNT {
    if row_numbers[i] > last_row do last_row = row_numbers[i]
  }


  for row in 0..<last_row+2 {
    accumulated_widths: f32

    element_count_in_row: int
    for i in 0..<ELEMENT_COUNT {
      if row_numbers[i] == row do element_count_in_row += 1
    }

    horizontal_margin: f32
    if scatter_evenly {
      widths := widths
      sum := math.sum(widths[:])
      horizontal_margin = (f32(state.screen_width) - sum) / f32(element_count_in_row)
    }

    for i in 0..<ELEMENT_COUNT {
      if row_numbers[i] != row do continue
      rects[i].height = element_height
      rects[i].width = widths[i]
      rects[i].x = f32(i + 1) * horizontal_margin + accumulated_widths
      rects[i].y = f32(row_numbers[i]) * (element_height + vertical_margin)
      accumulated_widths += widths[i]
    }
  }

  return
}
