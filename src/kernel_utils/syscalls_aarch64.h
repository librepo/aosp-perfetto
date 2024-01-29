/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SRC_KERNEL_UTILS_SYSCALLS_AARCH64_H_
#define SRC_KERNEL_UTILS_SYSCALLS_AARCH64_H_

#include <stdint.h>

namespace perfetto {
struct SyscallTable_Aarch64 {
  static constexpr char names[] =
      "sys_io_setup\0"                // 0
      "sys_io_destroy\0"              // 1
      "sys_io_submit\0"               // 2
      "sys_io_cancel\0"               // 3
      "sys_io_getevents\0"            // 4
      "sys_setxattr\0"                // 5
      "sys_lsetxattr\0"               // 6
      "sys_fsetxattr\0"               // 7
      "sys_getxattr\0"                // 8
      "sys_lgetxattr\0"               // 9
      "sys_fgetxattr\0"               // 10
      "sys_listxattr\0"               // 11
      "sys_llistxattr\0"              // 12
      "sys_flistxattr\0"              // 13
      "sys_removexattr\0"             // 14
      "sys_lremovexattr\0"            // 15
      "sys_fremovexattr\0"            // 16
      "sys_getcwd\0"                  // 17
      "sys_lookup_dcookie\0"          // 18
      "sys_eventfd2\0"                // 19
      "sys_epoll_create1\0"           // 20
      "sys_epoll_ctl\0"               // 21
      "sys_epoll_pwait\0"             // 22
      "sys_dup\0"                     // 23
      "sys_dup3\0"                    // 24
      "sys_fcntl\0"                   // 25
      "sys_inotify_init1\0"           // 26
      "sys_inotify_add_watch\0"       // 27
      "sys_inotify_rm_watch\0"        // 28
      "sys_ioctl\0"                   // 29
      "sys_ioprio_set\0"              // 30
      "sys_ioprio_get\0"              // 31
      "sys_flock\0"                   // 32
      "sys_mknodat\0"                 // 33
      "sys_mkdirat\0"                 // 34
      "sys_unlinkat\0"                // 35
      "sys_symlinkat\0"               // 36
      "sys_linkat\0"                  // 37
      "sys_renameat\0"                // 38
      "sys_umount2\0"                 // 39
      "sys_mount\0"                   // 40
      "sys_pivot_root\0"              // 41
      "sys_nfsservctl\0"              // 42
      "sys_statfs\0"                  // 43
      "sys_fstatfs\0"                 // 44
      "sys_truncate\0"                // 45
      "sys_ftruncate\0"               // 46
      "sys_fallocate\0"               // 47
      "sys_faccessat\0"               // 48
      "sys_chdir\0"                   // 49
      "sys_fchdir\0"                  // 50
      "sys_chroot\0"                  // 51
      "sys_fchmod\0"                  // 52
      "sys_fchmodat\0"                // 53
      "sys_fchownat\0"                // 54
      "sys_fchown\0"                  // 55
      "sys_openat\0"                  // 56
      "sys_close\0"                   // 57
      "sys_vhangup\0"                 // 58
      "sys_pipe2\0"                   // 59
      "sys_quotactl\0"                // 60
      "sys_getdents64\0"              // 61
      "sys_lseek\0"                   // 62
      "sys_read\0"                    // 63
      "sys_write\0"                   // 64
      "sys_readv\0"                   // 65
      "sys_writev\0"                  // 66
      "sys_pread64\0"                 // 67
      "sys_pwrite64\0"                // 68
      "sys_preadv\0"                  // 69
      "sys_pwritev\0"                 // 70
      "sys_sendfile\0"                // 71
      "sys_pselect6\0"                // 72
      "sys_ppoll\0"                   // 73
      "sys_signalfd4\0"               // 74
      "sys_vmsplice\0"                // 75
      "sys_splice\0"                  // 76
      "sys_tee\0"                     // 77
      "sys_readlinkat\0"              // 78
      "sys_fstatat\0"                 // 79
      "sys_fstat\0"                   // 80
      "sys_sync\0"                    // 81
      "sys_fsync\0"                   // 82
      "sys_fdatasync\0"               // 83
      "sys_sync_file_range\0"         // 84
      "sys_timerfd_create\0"          // 85
      "sys_timerfd_settime\0"         // 86
      "sys_timerfd_gettime\0"         // 87
      "sys_utimensat\0"               // 88
      "sys_acct\0"                    // 89
      "sys_capget\0"                  // 90
      "sys_capset\0"                  // 91
      "sys_personality\0"             // 92
      "sys_exit\0"                    // 93
      "sys_exit_group\0"              // 94
      "sys_waitid\0"                  // 95
      "sys_set_tid_address\0"         // 96
      "sys_unshare\0"                 // 97
      "sys_futex\0"                   // 98
      "sys_set_robust_list\0"         // 99
      "sys_get_robust_list\0"         // 100
      "sys_nanosleep\0"               // 101
      "sys_getitimer\0"               // 102
      "sys_setitimer\0"               // 103
      "sys_kexec_load\0"              // 104
      "sys_init_module\0"             // 105
      "sys_delete_module\0"           // 106
      "sys_timer_create\0"            // 107
      "sys_timer_gettime\0"           // 108
      "sys_timer_getoverrun\0"        // 109
      "sys_timer_settime\0"           // 110
      "sys_timer_delete\0"            // 111
      "sys_clock_settime\0"           // 112
      "sys_clock_gettime\0"           // 113
      "sys_clock_getres\0"            // 114
      "sys_clock_nanosleep\0"         // 115
      "sys_syslog\0"                  // 116
      "sys_ptrace\0"                  // 117
      "sys_sched_setparam\0"          // 118
      "sys_sched_setscheduler\0"      // 119
      "sys_sched_getscheduler\0"      // 120
      "sys_sched_getparam\0"          // 121
      "sys_sched_setaffinity\0"       // 122
      "sys_sched_getaffinity\0"       // 123
      "sys_sched_yield\0"             // 124
      "sys_sched_get_priority_max\0"  // 125
      "sys_sched_get_priority_min\0"  // 126
      "sys_sched_rr_get_interval\0"   // 127
      "sys_restart_syscall\0"         // 128
      "sys_kill\0"                    // 129
      "sys_tkill\0"                   // 130
      "sys_tgkill\0"                  // 131
      "sys_sigaltstack\0"             // 132
      "sys_rt_sigsuspend\0"           // 133
      "sys_rt_sigaction\0"            // 134
      "sys_rt_sigprocmask\0"          // 135
      "sys_rt_sigpending\0"           // 136
      "sys_rt_sigtimedwait\0"         // 137
      "sys_rt_sigqueueinfo\0"         // 138
      "sys_rt_sigreturn\0"            // 139
      "sys_setpriority\0"             // 140
      "sys_getpriority\0"             // 141
      "sys_reboot\0"                  // 142
      "sys_setregid\0"                // 143
      "sys_setgid\0"                  // 144
      "sys_setreuid\0"                // 145
      "sys_setuid\0"                  // 146
      "sys_setresuid\0"               // 147
      "sys_getresuid\0"               // 148
      "sys_setresgid\0"               // 149
      "sys_getresgid\0"               // 150
      "sys_setfsuid\0"                // 151
      "sys_setfsgid\0"                // 152
      "sys_times\0"                   // 153
      "sys_setpgid\0"                 // 154
      "sys_getpgid\0"                 // 155
      "sys_getsid\0"                  // 156
      "sys_setsid\0"                  // 157
      "sys_getgroups\0"               // 158
      "sys_setgroups\0"               // 159
      "sys_uname\0"                   // 160
      "sys_sethostname\0"             // 161
      "sys_setdomainname\0"           // 162
      "sys_getrlimit\0"               // 163
      "sys_setrlimit\0"               // 164
      "sys_getrusage\0"               // 165
      "sys_umask\0"                   // 166
      "sys_prctl\0"                   // 167
      "sys_getcpu\0"                  // 168
      "sys_gettimeofday\0"            // 169
      "sys_settimeofday\0"            // 170
      "sys_adjtimex\0"                // 171
      "sys_getpid\0"                  // 172
      "sys_getppid\0"                 // 173
      "sys_getuid\0"                  // 174
      "sys_geteuid\0"                 // 175
      "sys_getgid\0"                  // 176
      "sys_getegid\0"                 // 177
      "sys_gettid\0"                  // 178
      "sys_sysinfo\0"                 // 179
      "sys_mq_open\0"                 // 180
      "sys_mq_unlink\0"               // 181
      "sys_mq_timedsend\0"            // 182
      "sys_mq_timedreceive\0"         // 183
      "sys_mq_notify\0"               // 184
      "sys_mq_getsetattr\0"           // 185
      "sys_msgget\0"                  // 186
      "sys_msgctl\0"                  // 187
      "sys_msgrcv\0"                  // 188
      "sys_msgsnd\0"                  // 189
      "sys_semget\0"                  // 190
      "sys_semctl\0"                  // 191
      "sys_semtimedop\0"              // 192
      "sys_semop\0"                   // 193
      "sys_shmget\0"                  // 194
      "sys_shmctl\0"                  // 195
      "sys_shmat\0"                   // 196
      "sys_shmdt\0"                   // 197
      "sys_socket\0"                  // 198
      "sys_socketpair\0"              // 199
      "sys_bind\0"                    // 200
      "sys_listen\0"                  // 201
      "sys_accept\0"                  // 202
      "sys_connect\0"                 // 203
      "sys_getsockname\0"             // 204
      "sys_getpeername\0"             // 205
      "sys_sendto\0"                  // 206
      "sys_recvfrom\0"                // 207
      "sys_setsockopt\0"              // 208
      "sys_getsockopt\0"              // 209
      "sys_shutdown\0"                // 210
      "sys_sendmsg\0"                 // 211
      "sys_recvmsg\0"                 // 212
      "sys_readahead\0"               // 213
      "sys_brk\0"                     // 214
      "sys_munmap\0"                  // 215
      "sys_mremap\0"                  // 216
      "sys_add_key\0"                 // 217
      "sys_request_key\0"             // 218
      "sys_keyctl\0"                  // 219
      "sys_clone\0"                   // 220
      "sys_execve\0"                  // 221
      "sys_mmap\0"                    // 222
      "sys_fadvise64\0"               // 223
      "sys_swapon\0"                  // 224
      "sys_swapoff\0"                 // 225
      "sys_mprotect\0"                // 226
      "sys_msync\0"                   // 227
      "sys_mlock\0"                   // 228
      "sys_munlock\0"                 // 229
      "sys_mlockall\0"                // 230
      "sys_munlockall\0"              // 231
      "sys_mincore\0"                 // 232
      "sys_madvise\0"                 // 233
      "sys_remap_file_pages\0"        // 234
      "sys_mbind\0"                   // 235
      "sys_get_mempolicy\0"           // 236
      "sys_set_mempolicy\0"           // 237
      "sys_migrate_pages\0"           // 238
      "sys_move_pages\0"              // 239
      "sys_rt_tgsigqueueinfo\0"       // 240
      "sys_perf_event_open\0"         // 241
      "sys_accept4\0"                 // 242
      "sys_recvmmsg\0"                // 243
      "sys_arch_specific_syscall\0"   // 244
      "\0"                            // 245
      "\0"                            // 246
      "\0"                            // 247
      "\0"                            // 248
      "\0"                            // 249
      "\0"                            // 250
      "\0"                            // 251
      "\0"                            // 252
      "\0"                            // 253
      "\0"                            // 254
      "\0"                            // 255
      "\0"                            // 256
      "\0"                            // 257
      "\0"                            // 258
      "\0"                            // 259
      "sys_wait4\0"                   // 260
      "sys_prlimit64\0"               // 261
      "sys_fanotify_init\0"           // 262
      "sys_fanotify_mark\0"           // 263
      "sys_name_to_handle_at\0"       // 264
      "sys_open_by_handle_at\0"       // 265
      "sys_clock_adjtime\0"           // 266
      "sys_syncfs\0"                  // 267
      "sys_setns\0"                   // 268
      "sys_sendmmsg\0"                // 269
      "sys_process_vm_readv\0"        // 270
      "sys_process_vm_writev\0"       // 271
      "sys_kcmp\0"                    // 272
      "sys_finit_module\0"            // 273
      "sys_sched_setattr\0"           // 274
      "sys_sched_getattr\0"           // 275
      "sys_renameat2\0"               // 276
      "sys_seccomp\0"                 // 277
      "sys_getrandom\0"               // 278
      "sys_memfd_create\0"            // 279
      "sys_bpf\0"                     // 280
      "sys_execveat\0"                // 281
      "sys_userfaultfd\0"             // 282
      "sys_membarrier\0"              // 283
      "sys_mlock2\0"                  // 284
      "sys_copy_file_range\0"         // 285
      "sys_preadv2\0"                 // 286
      "sys_pwritev2\0"                // 287
      "sys_pkey_mprotect\0"           // 288
      "sys_pkey_alloc\0"              // 289
      "sys_pkey_free\0"               // 290
      "sys_statx\0"                   // 291
      "sys_io_pgetevents\0"           // 292
      "sys_rseq\0"                    // 293
      ;

  static constexpr uint32_t offsets[]{
      0,    13,   28,   42,   56,   73,   86,   100,  114,  127,  141,  155,
      169,  184,  199,  215,  232,  249,  260,  279,  292,  310,  324,  340,
      348,  357,  367,  385,  407,  428,  438,  453,  468,  478,  490,  502,
      515,  529,  540,  553,  565,  575,  590,  605,  616,  628,  641,  655,
      669,  683,  693,  704,  715,  726,  739,  752,  763,  774,  784,  796,
      806,  819,  834,  844,  853,  863,  873,  884,  896,  909,  920,  932,
      945,  958,  968,  982,  995,  1006, 1014, 1029, 1041, 1051, 1060, 1070,
      1084, 1104, 1123, 1143, 1163, 1177, 1186, 1197, 1208, 1224, 1233, 1248,
      1259, 1279, 1291, 1301, 1321, 1341, 1355, 1369, 1383, 1398, 1414, 1432,
      1449, 1467, 1488, 1506, 1523, 1541, 1559, 1576, 1596, 1607, 1618, 1637,
      1660, 1683, 1702, 1724, 1746, 1762, 1789, 1816, 1842, 1862, 1871, 1881,
      1892, 1908, 1926, 1943, 1962, 1980, 2000, 2020, 2037, 2053, 2069, 2080,
      2093, 2104, 2117, 2128, 2142, 2156, 2170, 2184, 2197, 2210, 2220, 2232,
      2244, 2255, 2266, 2280, 2294, 2304, 2320, 2338, 2352, 2366, 2380, 2390,
      2400, 2411, 2428, 2445, 2458, 2469, 2481, 2492, 2504, 2515, 2527, 2538,
      2550, 2562, 2576, 2593, 2613, 2627, 2645, 2656, 2667, 2678, 2689, 2700,
      2711, 2726, 2736, 2747, 2758, 2768, 2778, 2789, 2804, 2813, 2824, 2835,
      2847, 2863, 2879, 2890, 2903, 2918, 2933, 2946, 2958, 2970, 2984, 2992,
      3003, 3014, 3026, 3042, 3053, 3063, 3074, 3083, 3097, 3108, 3120, 3133,
      3143, 3153, 3165, 3178, 3193, 3205, 3217, 3238, 3248, 3266, 3284, 3302,
      3317, 3339, 3359, 3371, 3384, 3410, 3411, 3412, 3413, 3414, 3415, 3416,
      3417, 3418, 3419, 3420, 3421, 3422, 3423, 3424, 3425, 3435, 3449, 3467,
      3485, 3507, 3529, 3547, 3558, 3568, 3581, 3602, 3624, 3633, 3650, 3668,
      3686, 3700, 3712, 3726, 3743, 3751, 3764, 3780, 3795, 3806, 3826, 3838,
      3851, 3869, 3884, 3898, 3908, 3926};
};

}  // namespace perfetto

#endif  // SRC_KERNEL_UTILS_SYSCALLS_AARCH64_H_
