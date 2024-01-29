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

#ifndef SRC_KERNEL_UTILS_SYSCALLS_X86_64_H_
#define SRC_KERNEL_UTILS_SYSCALLS_X86_64_H_

#include <stdint.h>

namespace perfetto {

// See tools/extract_linux_syscall_tables .
struct SyscallTable_x86_64 {
  static constexpr char names[] =
      "sys_read\0"                    // 0
      "sys_write\0"                   // 1
      "sys_open\0"                    // 2
      "sys_close\0"                   // 3
      "sys_stat\0"                    // 4
      "sys_fstat\0"                   // 5
      "sys_lstat\0"                   // 6
      "sys_poll\0"                    // 7
      "sys_lseek\0"                   // 8
      "sys_mmap\0"                    // 9
      "sys_mprotect\0"                // 10
      "sys_munmap\0"                  // 11
      "sys_brk\0"                     // 12
      "sys_rt_sigaction\0"            // 13
      "sys_rt_sigprocmask\0"          // 14
      "sys_rt_sigreturn\0"            // 15
      "sys_ioctl\0"                   // 16
      "sys_pread64\0"                 // 17
      "sys_pwrite64\0"                // 18
      "sys_readv\0"                   // 19
      "sys_writev\0"                  // 20
      "sys_access\0"                  // 21
      "sys_pipe\0"                    // 22
      "sys_select\0"                  // 23
      "sys_sched_yield\0"             // 24
      "sys_mremap\0"                  // 25
      "sys_msync\0"                   // 26
      "sys_mincore\0"                 // 27
      "sys_madvise\0"                 // 28
      "sys_shmget\0"                  // 29
      "sys_shmat\0"                   // 30
      "sys_shmctl\0"                  // 31
      "sys_dup\0"                     // 32
      "sys_dup2\0"                    // 33
      "sys_pause\0"                   // 34
      "sys_nanosleep\0"               // 35
      "sys_getitimer\0"               // 36
      "sys_alarm\0"                   // 37
      "sys_setitimer\0"               // 38
      "sys_getpid\0"                  // 39
      "sys_sendfile\0"                // 40
      "sys_socket\0"                  // 41
      "sys_connect\0"                 // 42
      "sys_accept\0"                  // 43
      "sys_sendto\0"                  // 44
      "sys_recvfrom\0"                // 45
      "sys_sendmsg\0"                 // 46
      "sys_recvmsg\0"                 // 47
      "sys_shutdown\0"                // 48
      "sys_bind\0"                    // 49
      "sys_listen\0"                  // 50
      "sys_getsockname\0"             // 51
      "sys_getpeername\0"             // 52
      "sys_socketpair\0"              // 53
      "sys_setsockopt\0"              // 54
      "sys_getsockopt\0"              // 55
      "sys_clone\0"                   // 56
      "sys_fork\0"                    // 57
      "sys_vfork\0"                   // 58
      "sys_execve\0"                  // 59
      "sys_exit\0"                    // 60
      "sys_wait4\0"                   // 61
      "sys_kill\0"                    // 62
      "sys_uname\0"                   // 63
      "sys_semget\0"                  // 64
      "sys_semop\0"                   // 65
      "sys_semctl\0"                  // 66
      "sys_shmdt\0"                   // 67
      "sys_msgget\0"                  // 68
      "sys_msgsnd\0"                  // 69
      "sys_msgrcv\0"                  // 70
      "sys_msgctl\0"                  // 71
      "sys_fcntl\0"                   // 72
      "sys_flock\0"                   // 73
      "sys_fsync\0"                   // 74
      "sys_fdatasync\0"               // 75
      "sys_truncate\0"                // 76
      "sys_ftruncate\0"               // 77
      "sys_getdents\0"                // 78
      "sys_getcwd\0"                  // 79
      "sys_chdir\0"                   // 80
      "sys_fchdir\0"                  // 81
      "sys_rename\0"                  // 82
      "sys_mkdir\0"                   // 83
      "sys_rmdir\0"                   // 84
      "sys_creat\0"                   // 85
      "sys_link\0"                    // 86
      "sys_unlink\0"                  // 87
      "sys_symlink\0"                 // 88
      "sys_readlink\0"                // 89
      "sys_chmod\0"                   // 90
      "sys_fchmod\0"                  // 91
      "sys_chown\0"                   // 92
      "sys_fchown\0"                  // 93
      "sys_lchown\0"                  // 94
      "sys_umask\0"                   // 95
      "sys_gettimeofday\0"            // 96
      "sys_getrlimit\0"               // 97
      "sys_getrusage\0"               // 98
      "sys_sysinfo\0"                 // 99
      "sys_times\0"                   // 100
      "sys_ptrace\0"                  // 101
      "sys_getuid\0"                  // 102
      "sys_syslog\0"                  // 103
      "sys_getgid\0"                  // 104
      "sys_setuid\0"                  // 105
      "sys_setgid\0"                  // 106
      "sys_geteuid\0"                 // 107
      "sys_getegid\0"                 // 108
      "sys_setpgid\0"                 // 109
      "sys_getppid\0"                 // 110
      "sys_getpgrp\0"                 // 111
      "sys_setsid\0"                  // 112
      "sys_setreuid\0"                // 113
      "sys_setregid\0"                // 114
      "sys_getgroups\0"               // 115
      "sys_setgroups\0"               // 116
      "sys_setresuid\0"               // 117
      "sys_getresuid\0"               // 118
      "sys_setresgid\0"               // 119
      "sys_getresgid\0"               // 120
      "sys_getpgid\0"                 // 121
      "sys_setfsuid\0"                // 122
      "sys_setfsgid\0"                // 123
      "sys_getsid\0"                  // 124
      "sys_capget\0"                  // 125
      "sys_capset\0"                  // 126
      "sys_rt_sigpending\0"           // 127
      "sys_rt_sigtimedwait\0"         // 128
      "sys_rt_sigqueueinfo\0"         // 129
      "sys_rt_sigsuspend\0"           // 130
      "sys_sigaltstack\0"             // 131
      "sys_utime\0"                   // 132
      "sys_mknod\0"                   // 133
      "sys_uselib\0"                  // 134
      "sys_personality\0"             // 135
      "sys_ustat\0"                   // 136
      "sys_statfs\0"                  // 137
      "sys_fstatfs\0"                 // 138
      "sys_sysfs\0"                   // 139
      "sys_getpriority\0"             // 140
      "sys_setpriority\0"             // 141
      "sys_sched_setparam\0"          // 142
      "sys_sched_getparam\0"          // 143
      "sys_sched_setscheduler\0"      // 144
      "sys_sched_getscheduler\0"      // 145
      "sys_sched_get_priority_max\0"  // 146
      "sys_sched_get_priority_min\0"  // 147
      "sys_sched_rr_get_interval\0"   // 148
      "sys_mlock\0"                   // 149
      "sys_munlock\0"                 // 150
      "sys_mlockall\0"                // 151
      "sys_munlockall\0"              // 152
      "sys_vhangup\0"                 // 153
      "sys_modify_ldt\0"              // 154
      "sys_pivot_root\0"              // 155
      "sys__sysctl\0"                 // 156
      "sys_prctl\0"                   // 157
      "sys_arch_prctl\0"              // 158
      "sys_adjtimex\0"                // 159
      "sys_setrlimit\0"               // 160
      "sys_chroot\0"                  // 161
      "sys_sync\0"                    // 162
      "sys_acct\0"                    // 163
      "sys_settimeofday\0"            // 164
      "sys_mount\0"                   // 165
      "sys_umount2\0"                 // 166
      "sys_swapon\0"                  // 167
      "sys_swapoff\0"                 // 168
      "sys_reboot\0"                  // 169
      "sys_sethostname\0"             // 170
      "sys_setdomainname\0"           // 171
      "sys_iopl\0"                    // 172
      "sys_ioperm\0"                  // 173
      "sys_create_module\0"           // 174
      "sys_init_module\0"             // 175
      "sys_delete_module\0"           // 176
      "sys_get_kernel_syms\0"         // 177
      "sys_query_module\0"            // 178
      "sys_quotactl\0"                // 179
      "sys_nfsservctl\0"              // 180
      "sys_getpmsg\0"                 // 181
      "sys_putpmsg\0"                 // 182
      "sys_afs_syscall\0"             // 183
      "sys_tuxcall\0"                 // 184
      "sys_security\0"                // 185
      "sys_gettid\0"                  // 186
      "sys_readahead\0"               // 187
      "sys_setxattr\0"                // 188
      "sys_lsetxattr\0"               // 189
      "sys_fsetxattr\0"               // 190
      "sys_getxattr\0"                // 191
      "sys_lgetxattr\0"               // 192
      "sys_fgetxattr\0"               // 193
      "sys_listxattr\0"               // 194
      "sys_llistxattr\0"              // 195
      "sys_flistxattr\0"              // 196
      "sys_removexattr\0"             // 197
      "sys_lremovexattr\0"            // 198
      "sys_fremovexattr\0"            // 199
      "sys_tkill\0"                   // 200
      "sys_time\0"                    // 201
      "sys_futex\0"                   // 202
      "sys_sched_setaffinity\0"       // 203
      "sys_sched_getaffinity\0"       // 204
      "sys_set_thread_area\0"         // 205
      "sys_io_setup\0"                // 206
      "sys_io_destroy\0"              // 207
      "sys_io_getevents\0"            // 208
      "sys_io_submit\0"               // 209
      "sys_io_cancel\0"               // 210
      "sys_get_thread_area\0"         // 211
      "sys_lookup_dcookie\0"          // 212
      "sys_epoll_create\0"            // 213
      "sys_epoll_ctl_old\0"           // 214
      "sys_epoll_wait_old\0"          // 215
      "sys_remap_file_pages\0"        // 216
      "sys_getdents64\0"              // 217
      "sys_set_tid_address\0"         // 218
      "sys_restart_syscall\0"         // 219
      "sys_semtimedop\0"              // 220
      "sys_fadvise64\0"               // 221
      "sys_timer_create\0"            // 222
      "sys_timer_settime\0"           // 223
      "sys_timer_gettime\0"           // 224
      "sys_timer_getoverrun\0"        // 225
      "sys_timer_delete\0"            // 226
      "sys_clock_settime\0"           // 227
      "sys_clock_gettime\0"           // 228
      "sys_clock_getres\0"            // 229
      "sys_clock_nanosleep\0"         // 230
      "sys_exit_group\0"              // 231
      "sys_epoll_wait\0"              // 232
      "sys_epoll_ctl\0"               // 233
      "sys_tgkill\0"                  // 234
      "sys_utimes\0"                  // 235
      "sys_vserver\0"                 // 236
      "sys_mbind\0"                   // 237
      "sys_set_mempolicy\0"           // 238
      "sys_get_mempolicy\0"           // 239
      "sys_mq_open\0"                 // 240
      "sys_mq_unlink\0"               // 241
      "sys_mq_timedsend\0"            // 242
      "sys_mq_timedreceive\0"         // 243
      "sys_mq_notify\0"               // 244
      "sys_mq_getsetattr\0"           // 245
      "sys_kexec_load\0"              // 246
      "sys_waitid\0"                  // 247
      "sys_add_key\0"                 // 248
      "sys_request_key\0"             // 249
      "sys_keyctl\0"                  // 250
      "sys_ioprio_set\0"              // 251
      "sys_ioprio_get\0"              // 252
      "sys_inotify_init\0"            // 253
      "sys_inotify_add_watch\0"       // 254
      "sys_inotify_rm_watch\0"        // 255
      "sys_migrate_pages\0"           // 256
      "sys_openat\0"                  // 257
      "sys_mkdirat\0"                 // 258
      "sys_mknodat\0"                 // 259
      "sys_fchownat\0"                // 260
      "sys_futimesat\0"               // 261
      "sys_newfstatat\0"              // 262
      "sys_unlinkat\0"                // 263
      "sys_renameat\0"                // 264
      "sys_linkat\0"                  // 265
      "sys_symlinkat\0"               // 266
      "sys_readlinkat\0"              // 267
      "sys_fchmodat\0"                // 268
      "sys_faccessat\0"               // 269
      "sys_pselect6\0"                // 270
      "sys_ppoll\0"                   // 271
      "sys_unshare\0"                 // 272
      "sys_set_robust_list\0"         // 273
      "sys_get_robust_list\0"         // 274
      "sys_splice\0"                  // 275
      "sys_tee\0"                     // 276
      "sys_sync_file_range\0"         // 277
      "sys_vmsplice\0"                // 278
      "sys_move_pages\0"              // 279
      "sys_utimensat\0"               // 280
      "sys_epoll_pwait\0"             // 281
      "sys_signalfd\0"                // 282
      "sys_timerfd_create\0"          // 283
      "sys_eventfd\0"                 // 284
      "sys_fallocate\0"               // 285
      "sys_timerfd_settime\0"         // 286
      "sys_timerfd_gettime\0"         // 287
      "sys_accept4\0"                 // 288
      "sys_signalfd4\0"               // 289
      "sys_eventfd2\0"                // 290
      "sys_epoll_create1\0"           // 291
      "sys_dup3\0"                    // 292
      "sys_pipe2\0"                   // 293
      "sys_inotify_init1\0"           // 294
      "sys_preadv\0"                  // 295
      "sys_pwritev\0"                 // 296
      "sys_rt_tgsigqueueinfo\0"       // 297
      "sys_perf_event_open\0"         // 298
      "sys_recvmmsg\0"                // 299
      "sys_fanotify_init\0"           // 300
      "sys_fanotify_mark\0"           // 301
      "sys_prlimit64\0"               // 302
      "sys_name_to_handle_at\0"       // 303
      "sys_open_by_handle_at\0"       // 304
      "sys_clock_adjtime\0"           // 305
      "sys_syncfs\0"                  // 306
      "sys_sendmmsg\0"                // 307
      "sys_setns\0"                   // 308
      "sys_getcpu\0"                  // 309
      "sys_process_vm_readv\0"        // 310
      "sys_process_vm_writev\0"       // 311
      "sys_kcmp\0"                    // 312
      "sys_finit_module\0"            // 313
      "sys_sched_setattr\0"           // 314
      "sys_sched_getattr\0"           // 315
      "sys_renameat2\0"               // 316
      "sys_seccomp\0"                 // 317
      "sys_getrandom\0"               // 318
      "sys_memfd_create\0"            // 319
      "sys_kexec_file_load\0"         // 320
      "sys_bpf\0"                     // 321
      "sys_execveat\0"                // 322
      "sys_userfaultfd\0"             // 323
      "sys_membarrier\0"              // 324
      "sys_mlock2\0"                  // 325
      "sys_copy_file_range\0"         // 326
      "sys_preadv2\0"                 // 327
      "sys_pwritev2\0"                // 328
      "sys_pkey_mprotect\0"           // 329
      "sys_pkey_alloc\0"              // 330
      "sys_pkey_free\0"               // 331
      "sys_statx\0"                   // 332
      "sys_io_pgetevents\0"           // 333
      "sys_rseq\0"                    // 334
      "\0"                            // 335
      "\0"                            // 336
      "\0"                            // 337
      "\0"                            // 338
      "\0"                            // 339
      "\0"                            // 340
      "\0"                            // 341
      "\0"                            // 342
      "\0"                            // 343
      "\0"                            // 344
      "\0"                            // 345
      "\0"                            // 346
      "\0"                            // 347
      "\0"                            // 348
      "\0"                            // 349
      "\0"                            // 350
      "\0"                            // 351
      "\0"                            // 352
      "\0"                            // 353
      "\0"                            // 354
      "\0"                            // 355
      "\0"                            // 356
      "\0"                            // 357
      "\0"                            // 358
      "\0"                            // 359
      "\0"                            // 360
      "\0"                            // 361
      "\0"                            // 362
      "\0"                            // 363
      "\0"                            // 364
      "\0"                            // 365
      "\0"                            // 366
      "\0"                            // 367
      "\0"                            // 368
      "\0"                            // 369
      "\0"                            // 370
      "\0"                            // 371
      "\0"                            // 372
      "\0"                            // 373
      "\0"                            // 374
      "\0"                            // 375
      "\0"                            // 376
      "\0"                            // 377
      "\0"                            // 378
      "\0"                            // 379
      "\0"                            // 380
      "\0"                            // 381
      "\0"                            // 382
      "\0"                            // 383
      "\0"                            // 384
      "\0"                            // 385
      "\0"                            // 386
      "\0"                            // 387
      "\0"                            // 388
      "\0"                            // 389
      "\0"                            // 390
      "\0"                            // 391
      "\0"                            // 392
      "\0"                            // 393
      "\0"                            // 394
      "\0"                            // 395
      "\0"                            // 396
      "\0"                            // 397
      "\0"                            // 398
      "\0"                            // 399
      "\0"                            // 400
      "\0"                            // 401
      "\0"                            // 402
      "\0"                            // 403
      "\0"                            // 404
      "\0"                            // 405
      "\0"                            // 406
      "\0"                            // 407
      "\0"                            // 408
      "\0"                            // 409
      "\0"                            // 410
      "\0"                            // 411
      "\0"                            // 412
      "\0"                            // 413
      "\0"                            // 414
      "\0"                            // 415
      "\0"                            // 416
      "\0"                            // 417
      "\0"                            // 418
      "\0"                            // 419
      "\0"                            // 420
      "\0"                            // 421
      "\0"                            // 422
      "\0"                            // 423
      "\0"                            // 424
      "\0"                            // 425
      "\0"                            // 426
      "\0"                            // 427
      "\0"                            // 428
      "\0"                            // 429
      "\0"                            // 430
      "\0"                            // 431
      "\0"                            // 432
      "\0"                            // 433
      "\0"                            // 434
      "\0"                            // 435
      "\0"                            // 436
      "\0"                            // 437
      "\0"                            // 438
      "\0"                            // 439
      "\0"                            // 440
      "\0"                            // 441
      "\0"                            // 442
      "\0"                            // 443
      "\0"                            // 444
      "\0"                            // 445
      "\0"                            // 446
      "\0"                            // 447
      "\0"                            // 448
      "\0"                            // 449
      "\0"                            // 450
      "\0"                            // 451
      "\0"                            // 452
      "\0"                            // 453
      "\0"                            // 454
      "\0"                            // 455
      "\0"                            // 456
      "\0"                            // 457
      "\0"                            // 458
      "\0"                            // 459
      "\0"                            // 460
      "\0"                            // 461
      "\0"                            // 462
      "\0"                            // 463
      "\0"                            // 464
      "\0"                            // 465
      "\0"                            // 466
      "\0"                            // 467
      "\0"                            // 468
      "\0"                            // 469
      "\0"                            // 470
      "\0"                            // 471
      "\0"                            // 472
      "\0"                            // 473
      "\0"                            // 474
      "\0"                            // 475
      "\0"                            // 476
      "\0"                            // 477
      "\0"                            // 478
      "\0"                            // 479
      "\0"                            // 480
      "\0"                            // 481
      "\0"                            // 482
      "\0"                            // 483
      "\0"                            // 484
      "\0"                            // 485
      "\0"                            // 486
      "\0"                            // 487
      "\0"                            // 488
      "\0"                            // 489
      "\0"                            // 490
      "\0"                            // 491
      "\0"                            // 492
      "\0"                            // 493
      "\0"                            // 494
      "\0"                            // 495
      "\0"                            // 496
      "\0"                            // 497
      "\0"                            // 498
      "\0"                            // 499
      "\0"                            // 500
      "\0"                            // 501
      "\0"                            // 502
      "\0"                            // 503
      "\0"                            // 504
      "\0"                            // 505
      "\0"                            // 506
      "\0"                            // 507
      "\0"                            // 508
      "\0"                            // 509
      "\0"                            // 510
      "\0"                            // 511
      "sys_rt_sigaction\0"            // 512
      "sys_rt_sigreturn\0"            // 513
      "sys_ioctl\0"                   // 514
      "sys_readv\0"                   // 515
      "sys_writev\0"                  // 516
      "sys_recvfrom\0"                // 517
      "sys_sendmsg\0"                 // 518
      "sys_recvmsg\0"                 // 519
      "sys_execve\0"                  // 520
      "sys_ptrace\0"                  // 521
      "sys_rt_sigpending\0"           // 522
      "sys_rt_sigtimedwait\0"         // 523
      "sys_rt_sigqueueinfo\0"         // 524
      "sys_sigaltstack\0"             // 525
      "sys_timer_create\0"            // 526
      "sys_mq_notify\0"               // 527
      "sys_kexec_load\0"              // 528
      "sys_waitid\0"                  // 529
      "sys_set_robust_list\0"         // 530
      "sys_get_robust_list\0"         // 531
      "sys_vmsplice\0"                // 532
      "sys_move_pages\0"              // 533
      "sys_preadv\0"                  // 534
      "sys_pwritev\0"                 // 535
      "sys_rt_tgsigqueueinfo\0"       // 536
      "sys_recvmmsg\0"                // 537
      "sys_sendmmsg\0"                // 538
      "sys_process_vm_readv\0"        // 539
      "sys_process_vm_writev\0"       // 540
      "sys_setsockopt\0"              // 541
      "sys_getsockopt\0"              // 542
      "sys_io_setup\0"                // 543
      "sys_io_submit\0"               // 544
      "sys_execveat\0"                // 545
      "sys_preadv2\0"                 // 546
      "sys_pwritev2\0"                // 547
      ;

  static constexpr uint32_t offsets[]{
      0,    9,    19,   28,   38,   47,   57,   67,   76,   86,   95,   108,
      119,  127,  144,  163,  180,  190,  202,  215,  225,  236,  247,  256,
      267,  283,  294,  304,  316,  328,  339,  349,  360,  368,  377,  387,
      401,  415,  425,  439,  450,  463,  474,  486,  497,  508,  521,  533,
      545,  558,  567,  578,  594,  610,  625,  640,  655,  665,  674,  684,
      695,  704,  714,  723,  733,  744,  754,  765,  775,  786,  797,  808,
      819,  829,  839,  849,  863,  876,  890,  903,  914,  924,  935,  946,
      956,  966,  976,  985,  996,  1008, 1021, 1031, 1042, 1052, 1063, 1074,
      1084, 1101, 1115, 1129, 1141, 1151, 1162, 1173, 1184, 1195, 1206, 1217,
      1229, 1241, 1253, 1265, 1277, 1288, 1301, 1314, 1328, 1342, 1356, 1370,
      1384, 1398, 1410, 1423, 1436, 1447, 1458, 1469, 1487, 1507, 1527, 1545,
      1561, 1571, 1581, 1592, 1608, 1618, 1629, 1641, 1651, 1667, 1683, 1702,
      1721, 1744, 1767, 1794, 1821, 1847, 1857, 1869, 1882, 1897, 1909, 1924,
      1939, 1951, 1961, 1976, 1989, 2003, 2014, 2023, 2032, 2049, 2059, 2071,
      2082, 2094, 2105, 2121, 2139, 2148, 2159, 2177, 2193, 2211, 2231, 2248,
      2261, 2276, 2288, 2300, 2316, 2328, 2341, 2352, 2366, 2379, 2393, 2407,
      2420, 2434, 2448, 2462, 2477, 2492, 2508, 2525, 2542, 2552, 2561, 2571,
      2593, 2615, 2635, 2648, 2663, 2680, 2694, 2708, 2728, 2747, 2764, 2782,
      2801, 2822, 2837, 2857, 2877, 2892, 2906, 2923, 2941, 2959, 2980, 2997,
      3015, 3033, 3050, 3070, 3085, 3100, 3114, 3125, 3136, 3148, 3158, 3176,
      3194, 3206, 3220, 3237, 3257, 3271, 3289, 3304, 3315, 3327, 3343, 3354,
      3369, 3384, 3401, 3423, 3444, 3462, 3473, 3485, 3497, 3510, 3524, 3539,
      3552, 3565, 3576, 3590, 3605, 3618, 3632, 3645, 3655, 3667, 3687, 3707,
      3718, 3726, 3746, 3759, 3774, 3788, 3804, 3817, 3836, 3848, 3862, 3882,
      3902, 3914, 3928, 3941, 3959, 3968, 3978, 3996, 4007, 4019, 4041, 4061,
      4074, 4092, 4110, 4124, 4146, 4168, 4186, 4197, 4210, 4220, 4231, 4252,
      4274, 4283, 4300, 4318, 4336, 4350, 4362, 4376, 4393, 4413, 4421, 4434,
      4450, 4465, 4476, 4496, 4508, 4521, 4539, 4554, 4568, 4578, 4596, 4605,
      4606, 4607, 4608, 4609, 4610, 4611, 4612, 4613, 4614, 4615, 4616, 4617,
      4618, 4619, 4620, 4621, 4622, 4623, 4624, 4625, 4626, 4627, 4628, 4629,
      4630, 4631, 4632, 4633, 4634, 4635, 4636, 4637, 4638, 4639, 4640, 4641,
      4642, 4643, 4644, 4645, 4646, 4647, 4648, 4649, 4650, 4651, 4652, 4653,
      4654, 4655, 4656, 4657, 4658, 4659, 4660, 4661, 4662, 4663, 4664, 4665,
      4666, 4667, 4668, 4669, 4670, 4671, 4672, 4673, 4674, 4675, 4676, 4677,
      4678, 4679, 4680, 4681, 4682, 4683, 4684, 4685, 4686, 4687, 4688, 4689,
      4690, 4691, 4692, 4693, 4694, 4695, 4696, 4697, 4698, 4699, 4700, 4701,
      4702, 4703, 4704, 4705, 4706, 4707, 4708, 4709, 4710, 4711, 4712, 4713,
      4714, 4715, 4716, 4717, 4718, 4719, 4720, 4721, 4722, 4723, 4724, 4725,
      4726, 4727, 4728, 4729, 4730, 4731, 4732, 4733, 4734, 4735, 4736, 4737,
      4738, 4739, 4740, 4741, 4742, 4743, 4744, 4745, 4746, 4747, 4748, 4749,
      4750, 4751, 4752, 4753, 4754, 4755, 4756, 4757, 4758, 4759, 4760, 4761,
      4762, 4763, 4764, 4765, 4766, 4767, 4768, 4769, 4770, 4771, 4772, 4773,
      4774, 4775, 4776, 4777, 4778, 4779, 4780, 4781, 4782, 4799, 4816, 4826,
      4836, 4847, 4860, 4872, 4884, 4895, 4906, 4924, 4944, 4964, 4980, 4997,
      5011, 5026, 5037, 5057, 5077, 5090, 5105, 5116, 5128, 5150, 5163, 5176,
      5197, 5219, 5234, 5249, 5262, 5276, 5289, 5301};
};

}  // namespace perfetto

#endif  // SRC_KERNEL_UTILS_SYSCALLS_X86_64_H_
