/*
 * Copyright (C) 2022 The Android Open Source Project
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

// This is a stripped copy from the UAPI vm_sockets.h for making vsock without
// needing to #include <linux/vm_sockets.h>.

#ifndef SRC_BASE_VM_SOCKETS_H_
#define SRC_BASE_VM_SOCKETS_H_

#include <stdint.h>  // For uint8_t.
#include <sys/socket.h>

// Decalre kernel_sa_family_t without relying on other linux headers.
#ifdef kernel_sa_family_t
#error "Redefinition of kernel_sa_family_t."
#endif
using kernel_sa_family_t = unsigned short;
struct sockaddr_vm {
  kernel_sa_family_t svm_family;
  unsigned short svm_reserved1;
  unsigned int svm_port;
  unsigned int svm_cid;
  uint8_t svm_flags;
  unsigned char svm_zero[sizeof(struct sockaddr) - sizeof(kernel_sa_family_t) -
                         sizeof(unsigned short) - sizeof(unsigned int) -
                         sizeof(unsigned int) - sizeof(uint8_t)];
};

#endif  // SRC_BASE_VM_SOCKETS_H_
