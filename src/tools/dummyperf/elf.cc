/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/tools/dummyperf/elf.h"

#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/profiling/symbolizer/elf.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/build_id.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

class Reader {
 public:
  virtual ~Reader() {}
  virtual base::Status Seek(size_t pos) = 0;
  virtual base::Status Read(void* dst, size_t dst_size) = 0;
};

class FdReader : public Reader {
 public:
  explicit FdReader(base::ScopedFile fd) : fd_(std::move(fd)) {}
  base::Status Seek(size_t pos) override {
    if (pos > std::numeric_limits<ssize_t>::max()) {
      return base::ErrStatus("Invalid offset: %zu", pos);
    }
    if (lseek(fd_.get(), static_cast<ssize_t>(pos), SEEK_SET) != -1) {
      return base::OkStatus();
    }
    return base::ErrStatus("lseek error: %s", std::strerror(errno));
  }
  base::Status Read(void* dst, size_t dst_size) override {
    ssize_t res = base::Read(fd_.get(), dst, dst_size);
    if (res < 0) {
      base::ErrStatus("read error: %s", std::strerror(errno));
    } else if (static_cast<size_t>(res) != dst_size) {
      base::ErrStatus("read error: expected to read %zu, but got %zd", dst_size,
                      res);
    }
    return base::OkStatus();
  }

 private:
  base::ScopedFile fd_;
};

class TraceBlobViewReader : public Reader {
 public:
  explicit TraceBlobViewReader(TraceBlobView tbv) : tbv_(std::move(tbv)) {}
  base::Status Seek(size_t pos) override {
    if (pos > tbv_.size()) {
      return base::ErrStatus("Invalid offset: %zu", pos);
    }
    pos_ = pos;
    return base::OkStatus();
  }

  base::Status Read(void* dst, size_t dst_size) override {
    if (pos_ >= tbv_.size()) {
      return base::ErrStatus("read error: Past end");
    }
    size_t left = tbv_.size() - pos_;
    if (left < dst_size) {
     return base::ErrStatus("read error: expected to read %zu, but got %zu", dst_size,
                      left);
    }

    memcpy(dst, tbv_.data() + pos_, dst_size);

    return base::OkStatus();
  }

 private:
  TraceBlobView tbv_;
  size_t pos_ = 0;
};

class StringTable {
 public:
  explicit StringTable(TraceBlob data) : data_(std::move(data)) {}

  base::StringView GetString(size_t index) {
    if (index == 0) {
      return {};
    }

    if (index >= data_.size()) {
      return {};
    }

    const char* start = reinterpret_cast<const char*>(data_.data());
    const char* end = start + data_.size();
    start += index;

    const char* str_end = std::find(start, end, '\0');

    if (str_end == end) {
      return {};
    }

    return {start, static_cast<size_t>(str_end - start)};
  }

 private:
  TraceBlob data_;
};

uint8_t StType(uint8_t st_info) {
  return st_info & 0x0f;
}

template <typename Type>
const Type* CastTo(const void* ptr) {
  static_assert(std::has_unique_object_representations_v<
                typename std::remove_pointer<Type>::type>);
  PERFETTO_CHECK(reinterpret_cast<uintptr_t>(ptr) %
                     alignof(typename std::remove_pointer<Type>::type) ==
                 0);
  return reinterpret_cast<const Type*>(ptr);
}

template <typename EiClass>
class ElfImpl : public Elf {
 public:
  ElfImpl(std::string path, std::unique_ptr<Reader> reader)
      : path_(std::move(path)), reader_(std::move(reader)) {}
  ~ElfImpl() override = default;

  base::Status Init() {
    RETURN_IF_ERROR(reader_->Seek( 0));
    RETURN_IF_ERROR(reader_->Read( &ehdr_, sizeof(ehdr_)));

    if (ehdr_.e_phnum != 0) {
      RETURN_IF_ERROR(reader_->Seek( ehdr_.e_phoff));
      if (ehdr_.e_phentsize != sizeof(typename EiClass::Phdr)) {
        return base::ErrStatus("Unexpected e_phentsize: expected %zu got %zu",
                               sizeof(typename EiClass::Phdr),
                               static_cast<size_t>(ehdr_.e_phentsize));
      }
      phdr_table_.resize(ehdr_.e_phnum);
      RETURN_IF_ERROR(
          reader_->Read( &phdr_table_.front(), ehdr_.e_phentsize * ehdr_.e_phnum));
    }

    RETURN_IF_ERROR(reader_->Seek( ehdr_.e_shoff));
    if (ehdr_.e_shentsize != sizeof(typename EiClass::Shdr)) {
      return base::ErrStatus("Unexpected e_shentsize: expected %zu got %zu",
                             sizeof(typename EiClass::Shdr),
                             static_cast<size_t>(ehdr_.e_shentsize));
    }
    shdr_table_.resize(ehdr_.e_shnum);
    RETURN_IF_ERROR(reader_->Read( &shdr_table_.front(),
                         sizeof(typename EiClass::Shdr) * ehdr_.e_shnum));

    return base::OkStatus();
  }

  base::StatusOr<std::string> ReadBuildId() override {
    for (const auto& shdr : shdr_table_) {
      if (shdr.sh_type != profiling::SHT_NOTE) {
        continue;
      }

      RETURN_IF_ERROR(reader_->Seek( shdr.sh_offset));
      std::unique_ptr<uint8_t[]> section_data(new uint8_t[shdr.sh_size]);
      RETURN_IF_ERROR(reader_->Read( section_data.get(), shdr.sh_size));
      const uint8_t* const end = section_data.get() + shdr.sh_size;

      for (const uint8_t* ptr = section_data.get(); ptr < end;) {
        size_t size = static_cast<size_t>(end - ptr);
        if (size < sizeof(typename EiClass::Nhdr)) {
          return base::ErrStatus(
              "Invalid ELF. Not enough data to read Ndhr header.");
        }
        const auto& nhdr = *CastTo<typename EiClass::Nhdr>(ptr);
        uint64_t name_offset = 12;
        uint64_t desc_offset = name_offset + base::AlignUp<4>(nhdr.n_namesz);
        uint64_t entry_size = desc_offset + base::AlignUp<4>(nhdr.n_descsz);
        if (size < entry_size) {
          return base::ErrStatus(
              "Invalid ELF. Not enough data to read Ndhr data.");
        }
        // sz includes '\0'
        base::StringView name(reinterpret_cast<const char*>(ptr + name_offset),
                              nhdr.n_namesz < 1 ? 0 : nhdr.n_namesz - 1);

        if (nhdr.n_type != profiling::NT_GNU_BUILD_ID || name != "GNU") {
          ptr += entry_size;
          continue;
        }
        const char* start = reinterpret_cast<const char*>(ptr + desc_offset);
        return std::string(start, start + nhdr.n_descsz);
      }
    }
    return base::ErrStatus("ELF file has no build_id");
  }

  base::Status GetLoadBias(uint64_t& out) override {
    for (const auto& phdr : phdr_table_) {
      if (phdr.p_type != profiling::PT_LOAD ||
          !(phdr.p_flags & profiling::PF_X)) {
        continue;
      }

      out = phdr.p_vaddr - phdr.p_offset;
      return base::OkStatus();
    }
    return base::ErrStatus("No executable segments");
  }

  base::Status GetExecutableSegments(
      AddressRangeMap<TraceBlob>& segments_out) override {
    AddressRangeMap<TraceBlob> segments;
    for (const auto& phdr : phdr_table_) {
      if (phdr.p_type != profiling::PT_LOAD ||
          !(phdr.p_flags & profiling::PF_X)) {
        continue;
      }

      TraceBlob data = TraceBlob::Allocate(phdr.p_filesz);
      RETURN_IF_ERROR(reader_->Seek( phdr.p_offset));
      RETURN_IF_ERROR(reader_->Read( data.data(), data.size()));

      segments.Emplace(
          AddressRange::FromStartAndSize(phdr.p_vaddr, phdr.p_filesz),
          std::move(data));
    }
    segments_out = std::move(segments);
    return base::OkStatus();
  }

  base::Status GetSymbols(
      AddressRangeMap<base::StringView>& symbols_out) override {
    AddressRangeMap<base::StringView> symbols;

    for (const auto& sym_tab : shdr_table_) {
      if (sym_tab.sh_type != profiling::SHT_SYMTAB &&
          sym_tab.sh_type != profiling::SHT_DYNSYM) {
        continue;
      }

      RETURN_IF_ERROR(ForEachSym(sym_tab, [&symbols](
                                              const typename EiClass::Sym& sym,
                                              base::StringView name) {
        if (StType(sym.st_info) != profiling::STT_FUNC) {
          return;
        }
        symbols.Emplace(
            AddressRange::FromStartAndSize(sym.st_value, sym.st_size), name);
      }));
    }
    symbols_out = std::move(symbols);
    return base::OkStatus();
  }

  Type GetType() override {
    switch (ehdr_.e_type) {
      case profiling::ET_NONE:
        return Type::kNone;
      case profiling::ET_REL:
        return Type::kRelocatable;
      case profiling::ET_EXEC:
        return Type::kExecutable;
      case profiling::ET_DYN:
        return Type::kSharedObject;
      default:
        return Type::kUnknown;
    }
  }

  std::optional<base::StringView> GetSoName() override {
    auto* sh_dyn = FindSection(".dynamic");
    std::vector<typename EiClass::Dyn> dyn;
    if (!ReadDynTable(*sh_dyn, dyn).ok()) {
      return std::nullopt;
    }

    std::optional<typename EiClass::Addr> soname;
    std::optional<typename EiClass::Addr> strtab;
    for (const auto& d : dyn) {
      if (d.d_tag == profiling::DT_SONAME) {
        soname = d.d_un.d_ptr;
      }
      if (d.d_tag == profiling::DT_STRTAB) {
        strtab = d.d_un.d_ptr;
      }
    }

    if (!soname || !strtab) {
      return nullptr;
    }

    const typename EiClass::Shdr* sh_strtab;
    if (!GetStringTableSectionHeader(sh_dyn->sh_link, sh_strtab).ok()) {
      return nullptr;
    }
    if (*strtab != sh_strtab->sh_addr) {
      return nullptr;
    }
    StringTable* dyn_strtab;
    if (!FindStringTable(sh_dyn->sh_link, dyn_strtab).ok()) {
      return nullptr;
    }

    return dyn_strtab->GetString(*soname);
  }

  base::Status GetPltEntries(AddressRangeMap<base::StringView>& out) override {
    auto* sh_rela = FindSection(".rela.plt");
    if (!sh_rela) {
      out = {};
      return base::OkStatus();
    }
    std::vector<typename EiClass::Rela> rela;
    RETURN_IF_ERROR(ReadRelaTable(*sh_rela, rela));

    if (sh_rela->sh_link >= shdr_table_.size()) {
      return base::ErrStatus("Invalid sh_link value: %" PRIu32,
                             sh_rela->sh_link);
    }
    const auto& sh_dynsym = shdr_table_[sh_rela->sh_link];
    std::vector<typename EiClass::Sym> dynsym;
    RETURN_IF_ERROR(ReadSymTable(sh_dynsym, dynsym));

    StringTable* dynsym_strtab;
    RETURN_IF_ERROR(FindStringTable(sh_dynsym.sh_link, dynsym_strtab));

    rela.erase(
        std::remove_if(rela.begin(), rela.end(),
                       [](const typename EiClass::Rela& r) {
                         return !RTypeHasPltEntry(EiClass::RType(r.r_info));
                       }),
        rela.end());

    if (rela.empty()) {
      out = {};
      return base::OkStatus();
    }

    auto* sh_plt = FindSection(".plt");
    if (!sh_plt) {
      out = {};
      return base::OkStatus();
    }

    constexpr auto kFirstEntrySize = 32;

    auto estimated_entry_size =
        (sh_plt->sh_size - kFirstEntrySize) / rela.size();
    if ((sh_plt->sh_size - kFirstEntrySize) % rela.size() != 0) {
      PERFETTO_FATAL(
          "Unable to estimate olt entry size in ELF %s. sh_plt->sh_size: "
          "%" PRIu64 " rela.size(): %zu",
          path_.c_str(), static_cast<uint64_t>(sh_plt->sh_size), rela.size());
    }
    PERFETTO_CHECK((sh_plt->sh_size - kFirstEntrySize) % rela.size() == 0);

    AddressRangeMap<base::StringView> res;

    uint64_t start = sh_plt->sh_offset + kFirstEntrySize;

    for (const auto& r : rela) {
      auto sym = EiClass::RSym(r.r_info);
      if (sym >= dynsym.size()) {
        return base::ErrStatus("Invalid r_sym value: %" PRIu32, sym);
      }
      auto name = dynsym_strtab->GetString(dynsym[sym].st_name);
      res.Emplace(AddressRange::FromStartAndSize(start, estimated_entry_size),
                  name);
      start += estimated_entry_size;
    }

    out = std::move(res);

    return base::OkStatus();
  }

  base::FlatHashMap<base::StringView, AddressRange> GetExecutableSections()
      override {
    base::FlatHashMap<base::StringView, AddressRange> sections;
    for (const auto& shdr : shdr_table_) {
      static constexpr auto kAX =
          profiling::SHF_ALLOC | profiling::SHF_EXECINSTR;
      if ((shdr.sh_flags & kAX) == kAX) {
        sections.Insert(
            GetSectionHeaderStringTable().GetString(shdr.sh_name),
            AddressRange::FromStartAndSize(shdr.sh_offset, shdr.sh_size));
      }
    }
    return sections;
  }

 private:
  static bool RTypeHasPltEntry(typename EiClass::Word r_type) {
    switch (r_type) {
      case profiling::R_AARCH64_JUMP_SLOT:
        return true;
      case profiling::R_AARCH64_IRELATIVE:
        return false;
      default:
        PERFETTO_FATAL("Unknown r_type %" PRIu32, r_type);
    }
  }

  template <typename Callback>
  base::Status ForEachSym(const typename EiClass::Shdr& shdr, Callback cb) {
    PERFETTO_CHECK(shdr.sh_type == profiling::SHT_SYMTAB ||
                   shdr.sh_type == profiling::SHT_DYNSYM);

    if (shdr.sh_link >= shdr_table_.size()) {
      return base::ErrStatus("sh_link out ouf bounds");
    }

    StringTable* string_table;
    RETURN_IF_ERROR(FindStringTable(shdr.sh_link, string_table));

    std::vector<typename EiClass::Sym> sym_table;
    RETURN_IF_ERROR(ReadSymTable(shdr, sym_table));
    for (const auto& sym : sym_table) {
      cb(sym, string_table->GetString(sym.st_name));
    }
    return base::OkStatus();
  }

  const typename EiClass::Shdr* FindSection(base::StringView name) {
    for (const auto& shdr : shdr_table_) {
      if (auto n = GetSectionHeaderStringTable().GetString(shdr.sh_name);
          n == name) {
        return &shdr;
      }
    }
    return nullptr;
  }

  base::Status GetStringTableSectionHeader(typename EiClass::Word index,
                                           const typename EiClass::Shdr*& out) {
    if (index >= shdr_table_.size()) {
      return base::ErrStatus("SHT_STRTAB index out of bounds: %" PRIu32, index);
    }
    const auto& str_tab = shdr_table_[index];
    if (str_tab.sh_type != profiling::SHT_STRTAB) {
      return base::ErrStatus("index does not point to SHT_STRTAB");
    }
    out = &str_tab;
    return base::OkStatus();
  }

  base::Status FindStringTable(typename EiClass::Word index,
                               StringTable*& out) {
    if (auto it = string_tables_.find(index); it != string_tables_.end()) {
      out = &it->second;
      return base::OkStatus();
    }
    const typename EiClass::Shdr* str_tab;
    RETURN_IF_ERROR(GetStringTableSectionHeader(index, str_tab));
    auto data = TraceBlob::Allocate(str_tab->sh_size);
    RETURN_IF_ERROR(reader_->Seek( str_tab->sh_offset));
    RETURN_IF_ERROR(reader_->Read(data.data(), data.size()));

    out = &string_tables_.emplace(index, StringTable(std::move(data)))
               .first->second;
    return base::OkStatus();
  }

  StringTable& GetSectionHeaderStringTable() {
    StringTable* str_tab;
    PERFETTO_CHECK(FindStringTable(ehdr_.e_shstrndx, str_tab).ok());
    return *str_tab;
  }

  base::Status ReadDynTable(const typename EiClass::Shdr& shdr,
                            std::vector<typename EiClass::Dyn>& out) {
    PERFETTO_CHECK(shdr.sh_type == profiling::SHT_DYNAMIC);
    RETURN_IF_ERROR(reader_->Seek( shdr.sh_offset));
    if (shdr.sh_entsize != sizeof(typename EiClass::Dyn)) {
      return base::ErrStatus("Unexpected sh_entsize: expected %zu got %zu",
                             sizeof(typename EiClass::Dyn),
                             static_cast<size_t>(shdr.sh_entsize));
    }
    std::vector<typename EiClass::Dyn> table;
    table.resize(shdr.sh_size / shdr.sh_entsize);
    PERFETTO_CHECK(shdr.sh_size % shdr.sh_entsize == 0);
    RETURN_IF_ERROR(reader_->Read( &table.front(),
                         sizeof(typename EiClass::Dyn) * table.size()));

    out = std::move(table);
    return base::OkStatus();
  }

  base::Status ReadSymTable(const typename EiClass::Shdr& shdr,
                            std::vector<typename EiClass::Sym>& out) {
    PERFETTO_CHECK(shdr.sh_type == profiling::SHT_SYMTAB ||
                   shdr.sh_type == profiling::SHT_DYNSYM);

    RETURN_IF_ERROR(reader_->Seek( shdr.sh_offset));
    if (shdr.sh_entsize != sizeof(typename EiClass::Sym)) {
      return base::ErrStatus("Unexpected sh_entsize: expected %zu got %zu",
                             sizeof(typename EiClass::Sym),
                             static_cast<size_t>(shdr.sh_entsize));
    }
    std::vector<typename EiClass::Sym> table;
    table.resize(shdr.sh_size / shdr.sh_entsize);
    PERFETTO_CHECK(shdr.sh_size % shdr.sh_entsize == 0);
    RETURN_IF_ERROR(reader_->Read( &table.front(),
                         sizeof(typename EiClass::Sym) * table.size()));

    out = std::move(table);
    return base::OkStatus();
  }

  base::Status ReadRelaTable(const typename EiClass::Shdr& shdr,
                             std::vector<typename EiClass::Rela>& out) {
    if (shdr.sh_type != profiling::SHT_RELA) {
      return base::ErrStatus("Unexpected sh_type: expected SHT_RELA, got %s",
                             ShTypeToString(shdr.sh_type));
    }
    RETURN_IF_ERROR(reader_->Seek( shdr.sh_offset));
    if (shdr.sh_entsize != sizeof(typename EiClass::Rela)) {
      return base::ErrStatus("Unexpected sh_entsize: expected %zu got %zu",
                             sizeof(typename EiClass::Rela),
                             static_cast<size_t>(shdr.sh_entsize));
    }
    std::vector<typename EiClass::Rela> table;
    table.resize(shdr.sh_size / shdr.sh_entsize);
    PERFETTO_CHECK(shdr.sh_size % shdr.sh_entsize == 0);
    RETURN_IF_ERROR(reader_->Read( &table.front(),
                         sizeof(typename EiClass::Rela) * table.size()));

    out = std::move(table);
    return base::OkStatus();
  }

  const char* ShTypeToString(typename EiClass::Word type) {
    switch (type) {
      case profiling::SHT_SYMTAB:
        return "SHT_SYMTAB";

      case profiling::SHT_STRTAB:
        return "SHT_STRTAB";

      case profiling::SHT_RELA:
        return "SHT_RELA";

      case profiling::SHT_NOTE:
        return "SHT_NOTE";

      case profiling::SHT_DYNSYM:
        return "SHT_DYNSYM";

      default:
        return "SHT_UNKNOWN";
    }
  }

  std::string path_;
  std::unique_ptr<Reader> reader_;
  typename EiClass::Ehdr ehdr_;
  std::vector<typename EiClass::Phdr> phdr_table_;
  std::vector<typename EiClass::Shdr> shdr_table_;
  // Pointer stability needed.
  std::unordered_map<typename EiClass::Word, StringTable> string_tables_;
};

constexpr uint8_t kElfMagic[] = {profiling::ELFMAG0, profiling::ELFMAG1,
                                 profiling::ELFMAG2, profiling::ELFMAG3};


base::StatusOr<std::unique_ptr<Elf>> ReadImpl(std::string path, std::unique_ptr<Reader> reader) {
  RETURN_IF_ERROR(reader->Seek(0));
  uint8_t e_ident[profiling::EI_NIDENT];
  RETURN_IF_ERROR(reader->Read(e_ident, profiling::EI_NIDENT));

  if (memcmp(e_ident, kElfMagic, sizeof(kElfMagic)) != 0) {
    return base::ErrStatus("Not an elf file");
  }

  if (e_ident[profiling::EI_VERSION] != profiling::EV_CURRENT) {
    return base::ErrStatus("Expected ELF version %d, found %" PRIu8,
                           profiling::EV_CURRENT,
                           e_ident[profiling::EI_VERSION]);
  }

  if (e_ident[profiling::EI_DATA] != profiling::ELFDATA2LSB) {
    return base::ErrStatus("Only little endian supported");
  }

  if (e_ident[profiling::EI_CLASS] == profiling::ELFCLASS32) {
    auto elf = std::make_unique<ElfImpl<profiling::Elf32>>(path, std::move(reader));
    RETURN_IF_ERROR(elf->Init());
    return std::unique_ptr<Elf>(elf.release());
  }

  if (e_ident[profiling::EI_CLASS] == profiling::ELFCLASS64) {
    auto elf = std::make_unique<ElfImpl<profiling::Elf64>>(path, std::move(reader));
    RETURN_IF_ERROR(elf->Init());
    return std::unique_ptr<Elf>(elf.release());
  }

  return base::ErrStatus("Invalid EI_CLASS value: %" PRIu8,
                         e_ident[profiling::EI_CLASS]);
}

}  // namespace

// static
base::StatusOr<std::unique_ptr<Elf>> Elf::Read(const std::string& path, TraceBlobView tbv){
  return ReadImpl(path, std::make_unique<TraceBlobViewReader>(std::move(tbv)));
}

// static
base::StatusOr<std::unique_ptr<Elf>> Elf::Load(const std::string& path) {
  base::ScopedFile fd = base::OpenFile(path, O_RDONLY);
  if (!fd) {
    return base::ErrStatus("Failed to read file: %s", path.c_str());
  }

  return ReadImpl(path, std::make_unique<FdReader>(std::move(fd)));
}


// static
const char* Elf::ToCString(Elf::Type type) {
  switch (type) {
    case Elf::Type::kNone:
      return "ET_NONE";
    case Elf::Type::kRelocatable:
      return "ET_REL";
    case Elf::Type::kExecutable:
      return "ET_EXEC";
    case Elf::Type::kSharedObject:
      return "ET_DYN";
    case Elf::Type::kUnknown:
      return "<unknown>";
  }
}

Elf::~Elf() = default;

}  // namespace trace_processor
}  // namespace perfetto
