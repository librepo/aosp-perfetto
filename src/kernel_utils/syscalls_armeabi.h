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

#ifndef SRC_KERNEL_UTILS_SYSCALLS_ARMEABI_H_
#define SRC_KERNEL_UTILS_SYSCALLS_ARMEABI_H_

#include <stdint.h>

namespace perfetto {

// See tools/extract_linux_syscall_tables .
struct SyscallTable_ArmEabi {
  static constexpr char names[] =
      "sys_restart_syscall\0"         // 0
      "sys_exit\0"                    // 1
      "sys_fork\0"                    // 2
      "sys_read\0"                    // 3
      "sys_write\0"                   // 4
      "sys_open\0"                    // 5
      "sys_close\0"                   // 6
      "\0"                            // 7
      "sys_creat\0"                   // 8
      "sys_link\0"                    // 9
      "sys_unlink\0"                  // 10
      "sys_execve\0"                  // 11
      "sys_chdir\0"                   // 12
      "sys_time\0"                    // 13
      "sys_mknod\0"                   // 14
      "sys_chmod\0"                   // 15
      "sys_lchown\0"                  // 16
      "\0"                            // 17
      "\0"                            // 18
      "sys_lseek\0"                   // 19
      "sys_getpid\0"                  // 20
      "sys_mount\0"                   // 21
      "sys_umount\0"                  // 22
      "sys_setuid\0"                  // 23
      "sys_getuid\0"                  // 24
      "sys_stime\0"                   // 25
      "sys_ptrace\0"                  // 26
      "sys_alarm\0"                   // 27
      "\0"                            // 28
      "sys_pause\0"                   // 29
      "sys_utime\0"                   // 30
      "\0"                            // 31
      "\0"                            // 32
      "sys_access\0"                  // 33
      "sys_nice\0"                    // 34
      "\0"                            // 35
      "sys_sync\0"                    // 36
      "sys_kill\0"                    // 37
      "sys_rename\0"                  // 38
      "sys_mkdir\0"                   // 39
      "sys_rmdir\0"                   // 40
      "sys_dup\0"                     // 41
      "sys_pipe\0"                    // 42
      "sys_times\0"                   // 43
      "\0"                            // 44
      "sys_brk\0"                     // 45
      "sys_setgid\0"                  // 46
      "sys_getgid\0"                  // 47
      "\0"                            // 48
      "sys_geteuid\0"                 // 49
      "sys_getegid\0"                 // 50
      "sys_acct\0"                    // 51
      "sys_umount2\0"                 // 52
      "\0"                            // 53
      "sys_ioctl\0"                   // 54
      "sys_fcntl\0"                   // 55
      "\0"                            // 56
      "sys_setpgid\0"                 // 57
      "\0"                            // 58
      "\0"                            // 59
      "sys_umask\0"                   // 60
      "sys_chroot\0"                  // 61
      "sys_ustat\0"                   // 62
      "sys_dup2\0"                    // 63
      "sys_getppid\0"                 // 64
      "sys_getpgrp\0"                 // 65
      "sys_setsid\0"                  // 66
      "sys_sigaction\0"               // 67
      "\0"                            // 68
      "\0"                            // 69
      "sys_setreuid\0"                // 70
      "sys_setregid\0"                // 71
      "sys_sigsuspend\0"              // 72
      "sys_sigpending\0"              // 73
      "sys_sethostname\0"             // 74
      "sys_setrlimit\0"               // 75
      "sys_getrlimit\0"               // 76
      "sys_getrusage\0"               // 77
      "sys_gettimeofday\0"            // 78
      "sys_settimeofday\0"            // 79
      "sys_getgroups\0"               // 80
      "sys_setgroups\0"               // 81
      "sys_select\0"                  // 82
      "sys_symlink\0"                 // 83
      "\0"                            // 84
      "sys_readlink\0"                // 85
      "sys_uselib\0"                  // 86
      "sys_swapon\0"                  // 87
      "sys_reboot\0"                  // 88
      "sys_readdir\0"                 // 89
      "sys_mmap\0"                    // 90
      "sys_munmap\0"                  // 91
      "sys_truncate\0"                // 92
      "sys_ftruncate\0"               // 93
      "sys_fchmod\0"                  // 94
      "sys_fchown\0"                  // 95
      "sys_getpriority\0"             // 96
      "sys_setpriority\0"             // 97
      "\0"                            // 98
      "sys_statfs\0"                  // 99
      "sys_fstatfs\0"                 // 100
      "\0"                            // 101
      "sys_socketcall\0"              // 102
      "sys_syslog\0"                  // 103
      "sys_setitimer\0"               // 104
      "sys_getitimer\0"               // 105
      "sys_stat\0"                    // 106
      "sys_lstat\0"                   // 107
      "sys_fstat\0"                   // 108
      "\0"                            // 109
      "\0"                            // 110
      "sys_vhangup\0"                 // 111
      "\0"                            // 112
      "sys_syscall\0"                 // 113
      "sys_wait4\0"                   // 114
      "sys_swapoff\0"                 // 115
      "sys_sysinfo\0"                 // 116
      "sys_ipc\0"                     // 117
      "sys_fsync\0"                   // 118
      "sys_sigreturn\0"               // 119
      "sys_clone\0"                   // 120
      "sys_setdomainname\0"           // 121
      "sys_uname\0"                   // 122
      "\0"                            // 123
      "sys_adjtimex\0"                // 124
      "sys_mprotect\0"                // 125
      "sys_sigprocmask\0"             // 126
      "\0"                            // 127
      "sys_init_module\0"             // 128
      "sys_delete_module\0"           // 129
      "\0"                            // 130
      "sys_quotactl\0"                // 131
      "sys_getpgid\0"                 // 132
      "sys_fchdir\0"                  // 133
      "sys_bdflush\0"                 // 134
      "sys_sysfs\0"                   // 135
      "sys_personality\0"             // 136
      "\0"                            // 137
      "sys_setfsuid\0"                // 138
      "sys_setfsgid\0"                // 139
      "sys__llseek\0"                 // 140
      "sys_getdents\0"                // 141
      "sys__newselect\0"              // 142
      "sys_flock\0"                   // 143
      "sys_msync\0"                   // 144
      "sys_readv\0"                   // 145
      "sys_writev\0"                  // 146
      "sys_getsid\0"                  // 147
      "sys_fdatasync\0"               // 148
      "sys__sysctl\0"                 // 149
      "sys_mlock\0"                   // 150
      "sys_munlock\0"                 // 151
      "sys_mlockall\0"                // 152
      "sys_munlockall\0"              // 153
      "sys_sched_setparam\0"          // 154
      "sys_sched_getparam\0"          // 155
      "sys_sched_setscheduler\0"      // 156
      "sys_sched_getscheduler\0"      // 157
      "sys_sched_yield\0"             // 158
      "sys_sched_get_priority_max\0"  // 159
      "sys_sched_get_priority_min\0"  // 160
      "sys_sched_rr_get_interval\0"   // 161
      "sys_nanosleep\0"               // 162
      "sys_mremap\0"                  // 163
      "sys_setresuid\0"               // 164
      "sys_getresuid\0"               // 165
      "\0"                            // 166
      "\0"                            // 167
      "sys_poll\0"                    // 168
      "sys_nfsservctl\0"              // 169
      "sys_setresgid\0"               // 170
      "sys_getresgid\0"               // 171
      "sys_prctl\0"                   // 172
      "sys_rt_sigreturn\0"            // 173
      "sys_rt_sigaction\0"            // 174
      "sys_rt_sigprocmask\0"          // 175
      "sys_rt_sigpending\0"           // 176
      "sys_rt_sigtimedwait\0"         // 177
      "sys_rt_sigqueueinfo\0"         // 178
      "sys_rt_sigsuspend\0"           // 179
      "sys_pread64\0"                 // 180
      "sys_pwrite64\0"                // 181
      "sys_chown\0"                   // 182
      "sys_getcwd\0"                  // 183
      "sys_capget\0"                  // 184
      "sys_capset\0"                  // 185
      "sys_sigaltstack\0"             // 186
      "sys_sendfile\0"                // 187
      "\0"                            // 188
      "\0"                            // 189
      "sys_vfork\0"                   // 190
      "sys_ugetrlimit\0"              // 191
      "sys_mmap2\0"                   // 192
      "sys_truncate64\0"              // 193
      "sys_ftruncate64\0"             // 194
      "sys_stat64\0"                  // 195
      "sys_lstat64\0"                 // 196
      "sys_fstat64\0"                 // 197
      "sys_lchown32\0"                // 198
      "sys_getuid32\0"                // 199
      "sys_getgid32\0"                // 200
      "sys_geteuid32\0"               // 201
      "sys_getegid32\0"               // 202
      "sys_setreuid32\0"              // 203
      "sys_setregid32\0"              // 204
      "sys_getgroups32\0"             // 205
      "sys_setgroups32\0"             // 206
      "sys_fchown32\0"                // 207
      "sys_setresuid32\0"             // 208
      "sys_getresuid32\0"             // 209
      "sys_setresgid32\0"             // 210
      "sys_getresgid32\0"             // 211
      "sys_chown32\0"                 // 212
      "sys_setuid32\0"                // 213
      "sys_setgid32\0"                // 214
      "sys_setfsuid32\0"              // 215
      "sys_setfsgid32\0"              // 216
      "sys_getdents64\0"              // 217
      "sys_pivot_root\0"              // 218
      "sys_mincore\0"                 // 219
      "sys_madvise\0"                 // 220
      "sys_fcntl64\0"                 // 221
      "\0"                            // 222
      "\0"                            // 223
      "sys_gettid\0"                  // 224
      "sys_readahead\0"               // 225
      "sys_setxattr\0"                // 226
      "sys_lsetxattr\0"               // 227
      "sys_fsetxattr\0"               // 228
      "sys_getxattr\0"                // 229
      "sys_lgetxattr\0"               // 230
      "sys_fgetxattr\0"               // 231
      "sys_listxattr\0"               // 232
      "sys_llistxattr\0"              // 233
      "sys_flistxattr\0"              // 234
      "sys_removexattr\0"             // 235
      "sys_lremovexattr\0"            // 236
      "sys_fremovexattr\0"            // 237
      "sys_tkill\0"                   // 238
      "sys_sendfile64\0"              // 239
      "sys_futex\0"                   // 240
      "sys_sched_setaffinity\0"       // 241
      "sys_sched_getaffinity\0"       // 242
      "sys_io_setup\0"                // 243
      "sys_io_destroy\0"              // 244
      "sys_io_getevents\0"            // 245
      "sys_io_submit\0"               // 246
      "sys_io_cancel\0"               // 247
      "sys_exit_group\0"              // 248
      "sys_lookup_dcookie\0"          // 249
      "sys_epoll_create\0"            // 250
      "sys_epoll_ctl\0"               // 251
      "sys_epoll_wait\0"              // 252
      "sys_remap_file_pages\0"        // 253
      "\0"                            // 254
      "\0"                            // 255
      "sys_set_tid_address\0"         // 256
      "sys_timer_create\0"            // 257
      "sys_timer_settime\0"           // 258
      "sys_timer_gettime\0"           // 259
      "sys_timer_getoverrun\0"        // 260
      "sys_timer_delete\0"            // 261
      "sys_clock_settime\0"           // 262
      "sys_clock_gettime\0"           // 263
      "sys_clock_getres\0"            // 264
      "sys_clock_nanosleep\0"         // 265
      "sys_statfs64\0"                // 266
      "sys_fstatfs64\0"               // 267
      "sys_tgkill\0"                  // 268
      "sys_utimes\0"                  // 269
      "sys_arm_fadvise64_64\0"        // 270
      "sys_pciconfig_iobase\0"        // 271
      "sys_pciconfig_read\0"          // 272
      "sys_pciconfig_write\0"         // 273
      "sys_mq_open\0"                 // 274
      "sys_mq_unlink\0"               // 275
      "sys_mq_timedsend\0"            // 276
      "sys_mq_timedreceive\0"         // 277
      "sys_mq_notify\0"               // 278
      "sys_mq_getsetattr\0"           // 279
      "sys_waitid\0"                  // 280
      "sys_socket\0"                  // 281
      "sys_bind\0"                    // 282
      "sys_connect\0"                 // 283
      "sys_listen\0"                  // 284
      "sys_accept\0"                  // 285
      "sys_getsockname\0"             // 286
      "sys_getpeername\0"             // 287
      "sys_socketpair\0"              // 288
      "sys_send\0"                    // 289
      "sys_sendto\0"                  // 290
      "sys_recv\0"                    // 291
      "sys_recvfrom\0"                // 292
      "sys_shutdown\0"                // 293
      "sys_setsockopt\0"              // 294
      "sys_getsockopt\0"              // 295
      "sys_sendmsg\0"                 // 296
      "sys_recvmsg\0"                 // 297
      "sys_semop\0"                   // 298
      "sys_semget\0"                  // 299
      "sys_semctl\0"                  // 300
      "sys_msgsnd\0"                  // 301
      "sys_msgrcv\0"                  // 302
      "sys_msgget\0"                  // 303
      "sys_msgctl\0"                  // 304
      "sys_shmat\0"                   // 305
      "sys_shmdt\0"                   // 306
      "sys_shmget\0"                  // 307
      "sys_shmctl\0"                  // 308
      "sys_add_key\0"                 // 309
      "sys_request_key\0"             // 310
      "sys_keyctl\0"                  // 311
      "sys_semtimedop\0"              // 312
      "sys_vserver\0"                 // 313
      "sys_ioprio_set\0"              // 314
      "sys_ioprio_get\0"              // 315
      "sys_inotify_init\0"            // 316
      "sys_inotify_add_watch\0"       // 317
      "sys_inotify_rm_watch\0"        // 318
      "sys_mbind\0"                   // 319
      "sys_get_mempolicy\0"           // 320
      "sys_set_mempolicy\0"           // 321
      "sys_openat\0"                  // 322
      "sys_mkdirat\0"                 // 323
      "sys_mknodat\0"                 // 324
      "sys_fchownat\0"                // 325
      "sys_futimesat\0"               // 326
      "sys_fstatat64\0"               // 327
      "sys_unlinkat\0"                // 328
      "sys_renameat\0"                // 329
      "sys_linkat\0"                  // 330
      "sys_symlinkat\0"               // 331
      "sys_readlinkat\0"              // 332
      "sys_fchmodat\0"                // 333
      "sys_faccessat\0"               // 334
      "sys_pselect6\0"                // 335
      "sys_ppoll\0"                   // 336
      "sys_unshare\0"                 // 337
      "sys_set_robust_list\0"         // 338
      "sys_get_robust_list\0"         // 339
      "sys_splice\0"                  // 340
      "sys_arm_sync_file_range\0"     // 341
      "sys_tee\0"                     // 342
      "sys_vmsplice\0"                // 343
      "sys_move_pages\0"              // 344
      "sys_getcpu\0"                  // 345
      "sys_epoll_pwait\0"             // 346
      "sys_kexec_load\0"              // 347
      "sys_utimensat\0"               // 348
      "sys_signalfd\0"                // 349
      "sys_timerfd_create\0"          // 350
      "sys_eventfd\0"                 // 351
      "sys_fallocate\0"               // 352
      "sys_timerfd_settime\0"         // 353
      "sys_timerfd_gettime\0"         // 354
      "sys_signalfd4\0"               // 355
      "sys_eventfd2\0"                // 356
      "sys_epoll_create1\0"           // 357
      "sys_dup3\0"                    // 358
      "sys_pipe2\0"                   // 359
      "sys_inotify_init1\0"           // 360
      "sys_preadv\0"                  // 361
      "sys_pwritev\0"                 // 362
      "sys_rt_tgsigqueueinfo\0"       // 363
      "sys_perf_event_open\0"         // 364
      "sys_recvmmsg\0"                // 365
      "sys_accept4\0"                 // 366
      "sys_fanotify_init\0"           // 367
      "sys_fanotify_mark\0"           // 368
      "sys_prlimit64\0"               // 369
      "sys_name_to_handle_at\0"       // 370
      "sys_open_by_handle_at\0"       // 371
      "sys_clock_adjtime\0"           // 372
      "sys_syncfs\0"                  // 373
      "sys_sendmmsg\0"                // 374
      "sys_setns\0"                   // 375
      "sys_process_vm_readv\0"        // 376
      "sys_process_vm_writev\0"       // 377
      "sys_kcmp\0"                    // 378
      "sys_finit_module\0"            // 379
      "sys_sched_setattr\0"           // 380
      "sys_sched_getattr\0"           // 381
      "sys_renameat2\0"               // 382
      "sys_seccomp\0"                 // 383
      "sys_getrandom\0"               // 384
      "sys_memfd_create\0"            // 385
      "sys_bpf\0"                     // 386
      "sys_execveat\0"                // 387
      "sys_userfaultfd\0"             // 388
      "sys_membarrier\0"              // 389
      "sys_mlock2\0"                  // 390
      "sys_copy_file_range\0"         // 391
      "sys_preadv2\0"                 // 392
      "sys_pwritev2\0"                // 393
      "sys_pkey_mprotect\0"           // 394
      "sys_pkey_alloc\0"              // 395
      "sys_pkey_free\0"               // 396
      "sys_statx\0"                   // 397
      "sys_rseq\0"                    // 398
      "sys_io_pgetevents\0"           // 399
      ;

  static constexpr uint32_t offsets[]{
      0,    20,   29,   38,   47,   57,   66,   76,   77,   87,   96,   107,
      118,  128,  137,  147,  157,  168,  169,  170,  180,  191,  201,  212,
      223,  234,  244,  255,  265,  266,  276,  286,  287,  288,  299,  308,
      309,  318,  327,  338,  348,  358,  366,  375,  385,  386,  394,  405,
      416,  417,  429,  441,  450,  462,  463,  473,  483,  484,  496,  497,
      498,  508,  519,  529,  538,  550,  562,  573,  587,  588,  589,  602,
      615,  630,  645,  661,  675,  689,  703,  720,  737,  751,  765,  776,
      788,  789,  802,  813,  824,  835,  847,  856,  867,  880,  894,  905,
      916,  932,  948,  949,  960,  972,  973,  988,  999,  1013, 1027, 1036,
      1046, 1056, 1057, 1058, 1070, 1071, 1083, 1093, 1105, 1117, 1125, 1135,
      1149, 1159, 1177, 1187, 1188, 1201, 1214, 1230, 1231, 1247, 1265, 1266,
      1279, 1291, 1302, 1314, 1324, 1340, 1341, 1354, 1367, 1379, 1392, 1407,
      1417, 1427, 1437, 1448, 1459, 1473, 1485, 1495, 1507, 1520, 1535, 1554,
      1573, 1596, 1619, 1635, 1662, 1689, 1715, 1729, 1740, 1754, 1768, 1769,
      1770, 1779, 1794, 1808, 1822, 1832, 1849, 1866, 1885, 1903, 1923, 1943,
      1961, 1973, 1986, 1996, 2007, 2018, 2029, 2045, 2058, 2059, 2060, 2070,
      2085, 2095, 2110, 2126, 2137, 2149, 2161, 2174, 2187, 2200, 2214, 2228,
      2243, 2258, 2274, 2290, 2303, 2319, 2335, 2351, 2367, 2379, 2392, 2405,
      2420, 2435, 2450, 2465, 2477, 2489, 2501, 2502, 2503, 2514, 2528, 2541,
      2555, 2569, 2582, 2596, 2610, 2624, 2639, 2654, 2670, 2687, 2704, 2714,
      2729, 2739, 2761, 2783, 2796, 2811, 2828, 2842, 2856, 2871, 2890, 2907,
      2921, 2936, 2957, 2958, 2959, 2979, 2996, 3014, 3032, 3053, 3070, 3088,
      3106, 3123, 3143, 3156, 3170, 3181, 3192, 3213, 3234, 3253, 3273, 3285,
      3299, 3316, 3336, 3350, 3368, 3379, 3390, 3399, 3411, 3422, 3433, 3449,
      3465, 3480, 3489, 3500, 3509, 3522, 3535, 3550, 3565, 3577, 3589, 3599,
      3610, 3621, 3632, 3643, 3654, 3665, 3675, 3685, 3696, 3707, 3719, 3735,
      3746, 3761, 3773, 3788, 3803, 3820, 3842, 3863, 3873, 3891, 3909, 3920,
      3932, 3944, 3957, 3971, 3985, 3998, 4011, 4022, 4036, 4051, 4064, 4078,
      4091, 4101, 4113, 4133, 4153, 4164, 4188, 4196, 4209, 4224, 4235, 4251,
      4266, 4280, 4293, 4312, 4324, 4338, 4358, 4378, 4392, 4405, 4423, 4432,
      4442, 4460, 4471, 4483, 4505, 4525, 4538, 4550, 4568, 4586, 4600, 4622,
      4644, 4662, 4673, 4686, 4696, 4717, 4739, 4748, 4765, 4783, 4801, 4815,
      4827, 4841, 4858, 4866, 4879, 4895, 4910, 4921, 4941, 4953, 4966, 4984,
      4999, 5013, 5023, 5032};
};

}  // namespace perfetto

#endif  // SRC_KERNEL_UTILS_SYSCALLS_ARMEABI_H_
