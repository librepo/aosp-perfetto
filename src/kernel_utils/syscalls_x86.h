/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_KERNEL_UTILS_SYSCALLS_X86_H_
#define SRC_KERNEL_UTILS_SYSCALLS_X86_H_

#include <stdint.h>

namespace perfetto {

// See tools/extract_linux_syscall_tables .
struct SyscallTable_x86 {
  static constexpr char names[] =
      "sys_restart_syscall\0"         // 0
      "sys_exit\0"                    // 1
      "sys_fork\0"                    // 2
      "sys_read\0"                    // 3
      "sys_write\0"                   // 4
      "sys_open\0"                    // 5
      "sys_close\0"                   // 6
      "sys_waitpid\0"                 // 7
      "sys_creat\0"                   // 8
      "sys_link\0"                    // 9
      "sys_unlink\0"                  // 10
      "sys_execve\0"                  // 11
      "sys_chdir\0"                   // 12
      "sys_time\0"                    // 13
      "sys_mknod\0"                   // 14
      "sys_chmod\0"                   // 15
      "sys_lchown\0"                  // 16
      "sys_break\0"                   // 17
      "sys_oldstat\0"                 // 18
      "sys_lseek\0"                   // 19
      "sys_getpid\0"                  // 20
      "sys_mount\0"                   // 21
      "sys_umount\0"                  // 22
      "sys_setuid\0"                  // 23
      "sys_getuid\0"                  // 24
      "sys_stime\0"                   // 25
      "sys_ptrace\0"                  // 26
      "sys_alarm\0"                   // 27
      "sys_oldfstat\0"                // 28
      "sys_pause\0"                   // 29
      "sys_utime\0"                   // 30
      "sys_stty\0"                    // 31
      "sys_gtty\0"                    // 32
      "sys_access\0"                  // 33
      "sys_nice\0"                    // 34
      "sys_ftime\0"                   // 35
      "sys_sync\0"                    // 36
      "sys_kill\0"                    // 37
      "sys_rename\0"                  // 38
      "sys_mkdir\0"                   // 39
      "sys_rmdir\0"                   // 40
      "sys_dup\0"                     // 41
      "sys_pipe\0"                    // 42
      "sys_times\0"                   // 43
      "sys_prof\0"                    // 44
      "sys_brk\0"                     // 45
      "sys_setgid\0"                  // 46
      "sys_getgid\0"                  // 47
      "sys_signal\0"                  // 48
      "sys_geteuid\0"                 // 49
      "sys_getegid\0"                 // 50
      "sys_acct\0"                    // 51
      "sys_umount2\0"                 // 52
      "sys_lock\0"                    // 53
      "sys_ioctl\0"                   // 54
      "sys_fcntl\0"                   // 55
      "sys_mpx\0"                     // 56
      "sys_setpgid\0"                 // 57
      "sys_ulimit\0"                  // 58
      "sys_oldolduname\0"             // 59
      "sys_umask\0"                   // 60
      "sys_chroot\0"                  // 61
      "sys_ustat\0"                   // 62
      "sys_dup2\0"                    // 63
      "sys_getppid\0"                 // 64
      "sys_getpgrp\0"                 // 65
      "sys_setsid\0"                  // 66
      "sys_sigaction\0"               // 67
      "sys_sgetmask\0"                // 68
      "sys_ssetmask\0"                // 69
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
      "sys_oldlstat\0"                // 84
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
      "sys_profil\0"                  // 98
      "sys_statfs\0"                  // 99
      "sys_fstatfs\0"                 // 100
      "sys_ioperm\0"                  // 101
      "sys_socketcall\0"              // 102
      "sys_syslog\0"                  // 103
      "sys_setitimer\0"               // 104
      "sys_getitimer\0"               // 105
      "sys_stat\0"                    // 106
      "sys_lstat\0"                   // 107
      "sys_fstat\0"                   // 108
      "sys_olduname\0"                // 109
      "sys_iopl\0"                    // 110
      "sys_vhangup\0"                 // 111
      "sys_idle\0"                    // 112
      "sys_vm86old\0"                 // 113
      "sys_wait4\0"                   // 114
      "sys_swapoff\0"                 // 115
      "sys_sysinfo\0"                 // 116
      "sys_ipc\0"                     // 117
      "sys_fsync\0"                   // 118
      "sys_sigreturn\0"               // 119
      "sys_clone\0"                   // 120
      "sys_setdomainname\0"           // 121
      "sys_uname\0"                   // 122
      "sys_modify_ldt\0"              // 123
      "sys_adjtimex\0"                // 124
      "sys_mprotect\0"                // 125
      "sys_sigprocmask\0"             // 126
      "sys_create_module\0"           // 127
      "sys_init_module\0"             // 128
      "sys_delete_module\0"           // 129
      "sys_get_kernel_syms\0"         // 130
      "sys_quotactl\0"                // 131
      "sys_getpgid\0"                 // 132
      "sys_fchdir\0"                  // 133
      "sys_bdflush\0"                 // 134
      "sys_sysfs\0"                   // 135
      "sys_personality\0"             // 136
      "sys_afs_syscall\0"             // 137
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
      "sys_vm86\0"                    // 166
      "sys_query_module\0"            // 167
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
      "sys_getpmsg\0"                 // 188
      "sys_putpmsg\0"                 // 189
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
      "sys_pivot_root\0"              // 217
      "sys_mincore\0"                 // 218
      "sys_madvise\0"                 // 219
      "sys_getdents64\0"              // 220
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
      "sys_set_thread_area\0"         // 243
      "sys_get_thread_area\0"         // 244
      "sys_io_setup\0"                // 245
      "sys_io_destroy\0"              // 246
      "sys_io_getevents\0"            // 247
      "sys_io_submit\0"               // 248
      "sys_io_cancel\0"               // 249
      "sys_fadvise64\0"               // 250
      "\0"                            // 251
      "sys_exit_group\0"              // 252
      "sys_lookup_dcookie\0"          // 253
      "sys_epoll_create\0"            // 254
      "sys_epoll_ctl\0"               // 255
      "sys_epoll_wait\0"              // 256
      "sys_remap_file_pages\0"        // 257
      "sys_set_tid_address\0"         // 258
      "sys_timer_create\0"            // 259
      "sys_timer_settime\0"           // 260
      "sys_timer_gettime\0"           // 261
      "sys_timer_getoverrun\0"        // 262
      "sys_timer_delete\0"            // 263
      "sys_clock_settime\0"           // 264
      "sys_clock_gettime\0"           // 265
      "sys_clock_getres\0"            // 266
      "sys_clock_nanosleep\0"         // 267
      "sys_statfs64\0"                // 268
      "sys_fstatfs64\0"               // 269
      "sys_tgkill\0"                  // 270
      "sys_utimes\0"                  // 271
      "sys_fadvise64_64\0"            // 272
      "sys_vserver\0"                 // 273
      "sys_mbind\0"                   // 274
      "sys_get_mempolicy\0"           // 275
      "sys_set_mempolicy\0"           // 276
      "sys_mq_open\0"                 // 277
      "sys_mq_unlink\0"               // 278
      "sys_mq_timedsend\0"            // 279
      "sys_mq_timedreceive\0"         // 280
      "sys_mq_notify\0"               // 281
      "sys_mq_getsetattr\0"           // 282
      "sys_kexec_load\0"              // 283
      "sys_waitid\0"                  // 284
      "\0"                            // 285
      "sys_add_key\0"                 // 286
      "sys_request_key\0"             // 287
      "sys_keyctl\0"                  // 288
      "sys_ioprio_set\0"              // 289
      "sys_ioprio_get\0"              // 290
      "sys_inotify_init\0"            // 291
      "sys_inotify_add_watch\0"       // 292
      "sys_inotify_rm_watch\0"        // 293
      "sys_migrate_pages\0"           // 294
      "sys_openat\0"                  // 295
      "sys_mkdirat\0"                 // 296
      "sys_mknodat\0"                 // 297
      "sys_fchownat\0"                // 298
      "sys_futimesat\0"               // 299
      "sys_fstatat64\0"               // 300
      "sys_unlinkat\0"                // 301
      "sys_renameat\0"                // 302
      "sys_linkat\0"                  // 303
      "sys_symlinkat\0"               // 304
      "sys_readlinkat\0"              // 305
      "sys_fchmodat\0"                // 306
      "sys_faccessat\0"               // 307
      "sys_pselect6\0"                // 308
      "sys_ppoll\0"                   // 309
      "sys_unshare\0"                 // 310
      "sys_set_robust_list\0"         // 311
      "sys_get_robust_list\0"         // 312
      "sys_splice\0"                  // 313
      "sys_sync_file_range\0"         // 314
      "sys_tee\0"                     // 315
      "sys_vmsplice\0"                // 316
      "sys_move_pages\0"              // 317
      "sys_getcpu\0"                  // 318
      "sys_epoll_pwait\0"             // 319
      "sys_utimensat\0"               // 320
      "sys_signalfd\0"                // 321
      "sys_timerfd_create\0"          // 322
      "sys_eventfd\0"                 // 323
      "sys_fallocate\0"               // 324
      "sys_timerfd_settime\0"         // 325
      "sys_timerfd_gettime\0"         // 326
      "sys_signalfd4\0"               // 327
      "sys_eventfd2\0"                // 328
      "sys_epoll_create1\0"           // 329
      "sys_dup3\0"                    // 330
      "sys_pipe2\0"                   // 331
      "sys_inotify_init1\0"           // 332
      "sys_preadv\0"                  // 333
      "sys_pwritev\0"                 // 334
      "sys_rt_tgsigqueueinfo\0"       // 335
      "sys_perf_event_open\0"         // 336
      "sys_recvmmsg\0"                // 337
      "sys_fanotify_init\0"           // 338
      "sys_fanotify_mark\0"           // 339
      "sys_prlimit64\0"               // 340
      "sys_name_to_handle_at\0"       // 341
      "sys_open_by_handle_at\0"       // 342
      "sys_clock_adjtime\0"           // 343
      "sys_syncfs\0"                  // 344
      "sys_sendmmsg\0"                // 345
      "sys_setns\0"                   // 346
      "sys_process_vm_readv\0"        // 347
      "sys_process_vm_writev\0"       // 348
      "sys_kcmp\0"                    // 349
      "sys_finit_module\0"            // 350
      "sys_sched_setattr\0"           // 351
      "sys_sched_getattr\0"           // 352
      "sys_renameat2\0"               // 353
      "sys_seccomp\0"                 // 354
      "sys_getrandom\0"               // 355
      "sys_memfd_create\0"            // 356
      "sys_bpf\0"                     // 357
      "sys_execveat\0"                // 358
      "sys_socket\0"                  // 359
      "sys_socketpair\0"              // 360
      "sys_bind\0"                    // 361
      "sys_connect\0"                 // 362
      "sys_listen\0"                  // 363
      "sys_accept4\0"                 // 364
      "sys_getsockopt\0"              // 365
      "sys_setsockopt\0"              // 366
      "sys_getsockname\0"             // 367
      "sys_getpeername\0"             // 368
      "sys_sendto\0"                  // 369
      "sys_sendmsg\0"                 // 370
      "sys_recvfrom\0"                // 371
      "sys_recvmsg\0"                 // 372
      "sys_shutdown\0"                // 373
      "sys_userfaultfd\0"             // 374
      "sys_membarrier\0"              // 375
      "sys_mlock2\0"                  // 376
      "sys_copy_file_range\0"         // 377
      "sys_preadv2\0"                 // 378
      "sys_pwritev2\0"                // 379
      "sys_pkey_mprotect\0"           // 380
      "sys_pkey_alloc\0"              // 381
      "sys_pkey_free\0"               // 382
      "sys_statx\0"                   // 383
      "sys_arch_prctl\0"              // 384
      "sys_io_pgetevents\0"           // 385
      "sys_rseq\0"                    // 386
      ;

  static constexpr uint32_t offsets[]{
      0,    20,   29,   38,   47,   57,   66,   76,   88,   98,   107,  118,
      129,  139,  148,  158,  168,  179,  189,  201,  211,  222,  232,  243,
      254,  265,  275,  286,  296,  309,  319,  329,  338,  347,  358,  367,
      377,  386,  395,  406,  416,  426,  434,  443,  453,  462,  470,  481,
      492,  503,  515,  527,  536,  548,  557,  567,  577,  585,  597,  608,
      624,  634,  645,  655,  664,  676,  688,  699,  713,  726,  739,  752,
      765,  780,  795,  811,  825,  839,  853,  870,  887,  901,  915,  926,
      938,  951,  964,  975,  986,  997,  1009, 1018, 1029, 1042, 1056, 1067,
      1078, 1094, 1110, 1121, 1132, 1144, 1155, 1170, 1181, 1195, 1209, 1218,
      1228, 1238, 1251, 1260, 1272, 1281, 1293, 1303, 1315, 1327, 1335, 1345,
      1359, 1369, 1387, 1397, 1412, 1425, 1438, 1454, 1472, 1488, 1506, 1526,
      1539, 1551, 1562, 1574, 1584, 1600, 1616, 1629, 1642, 1654, 1667, 1682,
      1692, 1702, 1712, 1723, 1734, 1748, 1760, 1770, 1782, 1795, 1810, 1829,
      1848, 1871, 1894, 1910, 1937, 1964, 1990, 2004, 2015, 2029, 2043, 2052,
      2069, 2078, 2093, 2107, 2121, 2131, 2148, 2165, 2184, 2202, 2222, 2242,
      2260, 2272, 2285, 2295, 2306, 2317, 2328, 2344, 2357, 2369, 2381, 2391,
      2406, 2416, 2431, 2447, 2458, 2470, 2482, 2495, 2508, 2521, 2535, 2549,
      2564, 2579, 2595, 2611, 2624, 2640, 2656, 2672, 2688, 2700, 2713, 2726,
      2741, 2756, 2771, 2783, 2795, 2810, 2822, 2823, 2824, 2835, 2849, 2862,
      2876, 2890, 2903, 2917, 2931, 2945, 2960, 2975, 2991, 3008, 3025, 3035,
      3050, 3060, 3082, 3104, 3124, 3144, 3157, 3172, 3189, 3203, 3217, 3231,
      3232, 3247, 3266, 3283, 3297, 3312, 3333, 3353, 3370, 3388, 3406, 3427,
      3444, 3462, 3480, 3497, 3517, 3530, 3544, 3555, 3566, 3583, 3595, 3605,
      3623, 3641, 3653, 3667, 3684, 3704, 3718, 3736, 3751, 3762, 3763, 3775,
      3791, 3802, 3817, 3832, 3849, 3871, 3892, 3910, 3921, 3933, 3945, 3958,
      3972, 3986, 3999, 4012, 4023, 4037, 4052, 4065, 4079, 4092, 4102, 4114,
      4134, 4154, 4165, 4185, 4193, 4206, 4221, 4232, 4248, 4262, 4275, 4294,
      4306, 4320, 4340, 4360, 4374, 4387, 4405, 4414, 4424, 4442, 4453, 4465,
      4487, 4507, 4520, 4538, 4556, 4570, 4592, 4614, 4632, 4643, 4656, 4666,
      4687, 4709, 4718, 4735, 4753, 4771, 4785, 4797, 4811, 4828, 4836, 4849,
      4860, 4875, 4884, 4896, 4907, 4919, 4934, 4949, 4965, 4981, 4992, 5004,
      5017, 5029, 5042, 5058, 5073, 5084, 5104, 5116, 5129, 5147, 5162, 5176,
      5186, 5201, 5219};
};
}  // namespace perfetto

#endif  // SRC_KERNEL_UTILS_SYSCALLS_X86_H_
