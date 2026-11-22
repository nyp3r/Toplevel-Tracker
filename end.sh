#!/bin/zsh
sqlite3 toplevel-record.db 'UPDATE sessions SET end_time = datetime() WHERE end_time IS NULL'
