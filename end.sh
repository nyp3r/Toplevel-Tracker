#!/bin/zsh
pkill -f /home/nyp3r/Programming/toplevel-tracker/wayland/toplevel-recorder-process
sqlite3 toplevel-record.db 'UPDATE sessions SET end_time = datetime() WHERE end_time IS NULL'
echo "ran end.sh" > end_journal.txt
