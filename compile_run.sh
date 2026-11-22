#!/bin/bash
gcc toplevel-recorder.c protocols/ext-foreign-toplevel-list-client-protocol.c -o toplevel-recorder-process -lwayland-client -lsqlite3;./toplevel-recorder-process
