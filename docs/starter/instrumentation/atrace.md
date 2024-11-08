# Android atrace

_In this page, you'll TODO_

## Introduction

- atrace is Android's tracing system
- Been around since SDK X
- Explicit annotations added to code to give context on what the app is doing
- Lot of instrumentation already in the platform for APIs that apps call
- system processes (e.g. system_server) is also extensively instrumented so even
  without any additional instrumentation, can get a lot of insight into what
  your process is doing.
- NOTE: does not work for high performance but for most "app-level" stuff. Rough
  guide: if function is called less often than once every 10ms, tracing is fine,
  more it can start to have a perf impact.

## Collecting your first trace with atrace

## Adding your first tracing instrumentation

## Available types of instrumentation

## Next Steps

