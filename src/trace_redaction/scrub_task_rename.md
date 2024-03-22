# Scrub Task Rename Spec

## Background

`task_rename` are generated when a thread renames itself. This often happens after (but not limited to) a `task_newtask` event. The `task_rename` event exposes the threads old name and the threads new name.

## Protobuf Message(s)

### New task event

```javascript
event {
  timestamp: 6702094133317685
  pid: 6167
  task_newtask {
    pid: 7972
    comm: "adbd"
    clone_flags: 4001536
    oom_score_adj: -1000
  }
}
```

### Task rename event

```javascript
event {
  timestamp: 6702094133665498
  pid: 7972
  task_rename {
    pid: 7972
    oldcomm: "adbd"
    newcomm: "shell svc 7971"
    oom_score_adj: -1000
  }
}
```

## Method

A `task_rename` should be redacted when `event.pid` does not belong to that target package (`context.package_uid`). Since the pid's naming information will be removed everywhere, and naming information is effectively metadata, the whole event can be dropped without effecting the integrity of the trace.
