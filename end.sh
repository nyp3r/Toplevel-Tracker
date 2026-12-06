#!/bin/zsh
pkill -f /home/nyp3r/Programming/toplevel-tracker/wayland/toplevel-recorder-process >> end_journal.txt
sqlite3 /home/nyp3r/Programming/toplevel-tracker/wayland/toplevel-record.db 'UPDATE sessions SET end_time = datetime() WHERE end_time IS NULL' >> end_journal.txt
