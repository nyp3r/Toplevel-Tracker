#!/bin/bash

process="toplevel-recorder-process"
while true
do
    while pgrep -f "$process"
    do
       echo "Waiting for $process to exit"
       sleep 3
    done

    sqlite3 toplevel-record.db 'UPDATE sessions SET end_time = datetime() WHERE end_time IS NULL'
    echo "updated end times"
sleep 3
done
