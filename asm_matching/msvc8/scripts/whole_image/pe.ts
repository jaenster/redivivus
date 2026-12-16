// Read PE32 and PE32+ images the way pefile 2024.8.26 reads them: the same field names, the same
// section lookup and alignment rules, the same handling of truncated or inconsistent headers, and
// the same tables for imports, exports, resources, base relocations and debug records.
// Only the parts the whole-image tools use are here.

import { ORDINAL_NAMES } from "./ordlookup.ts";
import { PyError, bslice, buf, repr, struct } from "./std.ts";

export class PEFormatError extends PyError {
  value: unknown;
  constructor(value: unknown) {
    super(repr(value));
    this.value = value;
  }
  get pyType(): string {
    return "pefile.PEFormatError";
  }
}

const DIRECTORY_ENTRY_NAMES = [
  "IMAGE_DIRECTORY_ENTRY_EXPORT",
  "IMAGE_DIRECTORY_ENTRY_IMPORT",
  "IMAGE_DIRECTORY_ENTRY_RESOURCE",
  "IMAGE_DIRECTORY_ENTRY_EXCEPTION",
  "IMAGE_DIRECTORY_ENTRY_SECURITY",
  "IMAGE_DIRECTORY_ENTRY_BASERELOC",
  "IMAGE_DIRECTORY_ENTRY_DEBUG",
  "IMAGE_DIRECTORY_ENTRY_COPYRIGHT",
  "IMAGE_DIRECTORY_ENTRY_GLOBALPTR",
  "IMAGE_DIRECTORY_ENTRY_TLS",
  "IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG",
  "IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT",
  "IMAGE_DIRECTORY_ENTRY_IAT",
  "IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT",
  "IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR",
  "IMAGE_DIRECTORY_ENTRY_RESERVED",
];

/** DIRECTORY_ENTRY: name -> index and index -> name, like pefile's two-way dict. */
export const DIRECTORY_ENTRY: Record<string, number | string> = {};
DIRECTORY_ENTRY_NAMES.forEach((name, i) => {
  DIRECTORY_ENTRY[name] = i;
  DIRECTORY_ENTRY[i] = name;
});

const IMAGE_DOS_SIGNATURE = 0x5a4d;
const IMAGE_DOSZM_SIGNATURE = 0x4d5a;
const IMAGE_NE_SIGNATURE = 0x454e;
const IMAGE_LE_SIGNATURE = 0x454c;
const IMAGE_LX_SIGNATURE = 0x584c;
const IMAGE_TE_SIGNATURE = 0x5a56;
const IMAGE_NT_SIGNATURE = 0x00004550;
export const OPTIONAL_HEADER_MAGIC_PE = 0x10b;
export const OPTIONAL_HEADER_MAGIC_PE_PLUS = 0x20b;
const IMAGE_ORDINAL_FLAG = 0x80000000;
const IMAGE_ORDINAL_FLAG64 = 0x8000000000000000n;

const MAX_STRING_LENGTH = 0x100000;
const MAX_IMPORT_SYMBOLS = 0x2000;
const MAX_IMPORT_NAME_LENGTH = 0x200;
const MAX_DLL_LENGTH = 0x200;
const MAX_SYMBOL_NAME_LENGTH = 0x200;
const MAX_SECTIONS = 0x800;
const MAX_RESOURCE_ENTRIES = 0x8000;
const MAX_RESOURCE_DEPTH = 32;
const MAX_SYMBOL_EXPORT_COUNT = 0x2000;
const RT_STRING = 6;
const RT_VERSION = 16;

type Format = readonly [string, readonly string[]];

const IMAGE_DOS_HEADER_format: Format = [
  "IMAGE_DOS_HEADER",
  [
    "H,e_magic",
    "H,e_cblp",
    "H,e_cp",
    "H,e_crlc",
    "H,e_cparhdr",
    "H,e_minalloc",
    "H,e_maxalloc",
    "H,e_ss",
    "H,e_sp",
    "H,e_csum",
    "H,e_ip",
    "H,e_cs",
    "H,e_lfarlc",
    "H,e_ovno",
    "8s,e_res",
    "H,e_oemid",
    "H,e_oeminfo",
    "20s,e_res2",
    "I,e_lfanew",
  ],
];
const IMAGE_FILE_HEADER_format: Format = [
  "IMAGE_FILE_HEADER",
  [
    "H,Machine",
    "H,NumberOfSections",
    "I,TimeDateStamp",
    "I,PointerToSymbolTable",
    "I,NumberOfSymbols",
    "H,SizeOfOptionalHeader",
    "H,Characteristics",
  ],
];
const IMAGE_DATA_DIRECTORY_format: Format = ["IMAGE_DATA_DIRECTORY", ["I,VirtualAddress", "I,Size"]];
const OPTIONAL_HEADER_FIELDS = (wide: boolean) => [
  "H,Magic",
  "B,MajorLinkerVersion",
  "B,MinorLinkerVersion",
  "I,SizeOfCode",
  "I,SizeOfInitializedData",
  "I,SizeOfUninitializedData",
  "I,AddressOfEntryPoint",
  "I,BaseOfCode",
  ...(wide ? ["Q,ImageBase"] : ["I,BaseOfData", "I,ImageBase"]),
  "I,SectionAlignment",
  "I,FileAlignment",
  "H,MajorOperatingSystemVersion",
  "H,MinorOperatingSystemVersion",
  "H,MajorImageVersion",
  "H,MinorImageVersion",
  "H,MajorSubsystemVersion",
  "H,MinorSubsystemVersion",
  "I,Reserved1",
  "I,SizeOfImage",
  "I,SizeOfHeaders",
  "I,CheckSum",
  "H,Subsystem",
  "H,DllCharacteristics",
  ...(wide
    ? ["Q,SizeOfStackReserve", "Q,SizeOfStackCommit", "Q,SizeOfHeapReserve", "Q,SizeOfHeapCommit"]
    : ["I,SizeOfStackReserve", "I,SizeOfStackCommit", "I,SizeOfHeapReserve", "I,SizeOfHeapCommit"]),
  "I,LoaderFlags",
  "I,NumberOfRvaAndSizes",
];
const IMAGE_OPTIONAL_HEADER_format: Format = ["IMAGE_OPTIONAL_HEADER", OPTIONAL_HEADER_FIELDS(false)];
const IMAGE_OPTIONAL_HEADER64_format: Format = ["IMAGE_OPTIONAL_HEADER64", OPTIONAL_HEADER_FIELDS(true)];
const IMAGE_NT_HEADERS_format: Format = ["IMAGE_NT_HEADERS", ["I,Signature"]];
const IMAGE_SECTION_HEADER_format: Format = [
  "IMAGE_SECTION_HEADER",
  [
    "8s,Name",
    "I,Misc,Misc_PhysicalAddress,Misc_VirtualSize",
    "I,VirtualAddress",
    "I,SizeOfRawData",
    "I,PointerToRawData",
    "I,PointerToRelocations",
    "I,PointerToLinenumbers",
    "H,NumberOfRelocations",
    "H,NumberOfLinenumbers",
    "I,Characteristics",
  ],
];
const IMAGE_IMPORT_DESCRIPTOR_format: Format = [
  "IMAGE_IMPORT_DESCRIPTOR",
  ["I,OriginalFirstThunk,Characteristics", "I,TimeDateStamp", "I,ForwarderChain", "I,Name", "I,FirstThunk"],
];
const IMAGE_EXPORT_DIRECTORY_format: Format = [
  "IMAGE_EXPORT_DIRECTORY",
  [
    "I,Characteristics",
    "I,TimeDateStamp",
    "H,MajorVersion",
    "H,MinorVersion",
    "I,Name",
    "I,Base",
    "I,NumberOfFunctions",
    "I,NumberOfNames",
    "I,AddressOfFunctions",
    "I,AddressOfNames",
    "I,AddressOfNameOrdinals",
  ],
];
const IMAGE_RESOURCE_DIRECTORY_format: Format = [
  "IMAGE_RESOURCE_DIRECTORY",
  [
    "I,Characteristics",
    "I,TimeDateStamp",
    "H,MajorVersion",
    "H,MinorVersion",
    "H,NumberOfNamedEntries",
    "H,NumberOfIdEntries",
  ],
];
const IMAGE_RESOURCE_DIRECTORY_ENTRY_format: Format = ["IMAGE_RESOURCE_DIRECTORY_ENTRY", ["I,Name", "I,OffsetToData"]];
const IMAGE_RESOURCE_DATA_ENTRY_format: Format = [
  "IMAGE_RESOURCE_DATA_ENTRY",
  ["I,OffsetToData", "I,Size", "I,CodePage", "I,Reserved"],
];
const IMAGE_THUNK_DATA_format: Format = ["IMAGE_THUNK_DATA", ["I,ForwarderString,Function,Ordinal,AddressOfData"]];
const IMAGE_THUNK_DATA64_format: Format = ["IMAGE_THUNK_DATA", ["Q,ForwarderString,Function,Ordinal,AddressOfData"]];
const IMAGE_DEBUG_DIRECTORY_format: Format = [
  "IMAGE_DEBUG_DIRECTORY",
  [
    "I,Characteristics",
    "I,TimeDateStamp",
    "H,MajorVersion",
    "H,MinorVersion",
    "I,Type",
    "I,SizeOfData",
    "I,AddressOfRawData",
    "I,PointerToRawData",
  ],
];
const IMAGE_BASE_RELOCATION_format: Format = ["IMAGE_BASE_RELOCATION", ["I,VirtualAddress", "I,SizeOfBlock"]];
const IMAGE_BASE_RELOCATION_ENTRY_format: Format = ["IMAGE_BASE_RELOCATION_ENTRY", ["H,Data"]];

const STRUCT_SIZEOF_TYPES: Record<string, number> = {
  x: 1,
  c: 1,
  b: 1,
  B: 1,
  h: 2,
  H: 2,
  i: 4,
  I: 4,
  l: 4,
  L: 4,
  f: 4,
  q: 8,
  Q: 8,
  d: 8,
  s: 1,
};

function sizeof_type(t: string): number {
  let count = 1;
  let base = t;
  if (/^\d/.test(t)) {
    count = Number(t.replace(/\D/g, ""));
    base = t.replace(/\d/g, "");
  }
  return STRUCT_SIZEOF_TYPES[base] * count;
}

interface Layout {
  format_str: string;
  field_offsets: Map<string, number>;
  keys: string[][];
  format_length: number;
}

const layouts = new Map<string, Layout>();

function set_format(fields: readonly string[]): Layout {
  const id = fields.join("|");
  const cached = layouts.get(id);
  if (cached) return cached;
  let format_str = "<";
  const field_offsets = new Map<string, number>();
  const keys: string[][] = [];
  let offset = 0;
  for (const elm of fields) {
    if (!elm.includes(",")) continue;
    const comma = elm.indexOf(",");
    const elm_type = elm.slice(0, comma);
    format_str += elm_type;
    const names: string[] = [];
    for (let name of elm.slice(comma + 1).split(",")) {
      if (keys.some((k) => k.includes(name))) {
        const occ = keys.filter((k) => k.slice(0, name.length).join("") === name).length;
        name = `${name}_${occ}`;
      }
      names.push(name);
      field_offsets.set(name, offset);
    }
    offset += sizeof_type(elm_type);
    keys.push(names);
  }
  const layout = { format_str, field_offsets, keys, format_length: struct.calcsize(format_str) };
  layouts.set(id, layout);
  return layout;
}

/** A header structure: its fields are properties named as in pefile. */
export class Structure {
  [field: string]: any;
  name: string;
  __file_offset__: number;
  __layout__: Layout;
  __all_zeroes__ = false;
  /** The bytes this structure was unpacked from, as pefile's write() would pack them again. */
  __raw__: Buffer | null = null;

  constructor(format: Format, name?: string | null, file_offset?: number | null) {
    this.__layout__ = set_format(format[1]);
    this.__file_offset__ = file_offset ?? (null as unknown as number);
    this.name = name || format[0];
  }

  get_field_absolute_offset(field_name: string): number {
    return this.__file_offset__ + this.get_field_relative_offset(field_name);
  }

  get_field_relative_offset(field_name: string): number {
    const off = this.__layout__.field_offsets.get(field_name);
    if (off === undefined) throw new PyError(repr(field_name));
    return off;
  }

  get_file_offset(): number {
    return this.__file_offset__;
  }

  set_file_offset(offset: number): void {
    this.__file_offset__ = offset;
  }

  all_zeroes(): boolean {
    return this.__all_zeroes__;
  }

  sizeof(): number {
    return this.__layout__.format_length;
  }

  __unpack__(data: Uint8Array): void {
    const n = this.__layout__.format_length;
    let d = buf(data);
    if (d.length > n) d = d.subarray(0, n);
    else if (d.length < n) throw new PEFormatError("Data length less than expected header length.");
    if (d.every((x) => x === 0)) this.__all_zeroes__ = true;
    this.__raw__ = Buffer.from(d);
    const values = struct.unpack(this.__layout__.format_str, d);
    values.forEach((val, idx) => {
      for (const key of this.__layout__.keys[idx]) this[key] = val;
    });
  }
}

/** A section header with pefile's address arithmetic. */
export class SectionStructure extends Structure {
  pe: PE;
  PointerToRawData_adj: number | null = null;
  VirtualAddress_adj: number | null = null;
  section_min_addr: number | null = null;
  section_max_addr: number | null = null;
  next_section_virtual_address: number | null = null;

  constructor(format: Format, pe: PE) {
    super(format);
    this.pe = pe;
    this.PointerToRawData = null;
    this.VirtualAddress = null;
    this.SizeOfRawData = null;
    this.Misc_VirtualSize = null;
  }

  get_PointerToRawData_adj(): number {
    if (this.PointerToRawData_adj === null && this.PointerToRawData !== null) {
      let ptrd = this.pe.adjust_PointerToRawData(this.PointerToRawData);
      if (this.pe.OPTIONAL_HEADER.SectionAlignment < 0x1000) {
        if (this.PointerToRawData === this.VirtualAddress) ptrd = this.VirtualAddress;
      }
      this.PointerToRawData_adj = ptrd;
    }
    return this.PointerToRawData_adj as number;
  }

  get_VirtualAddress_adj(): number {
    if (this.VirtualAddress_adj === null && this.VirtualAddress !== null) {
      this.VirtualAddress_adj = this.pe.adjust_SectionAlignment(
        this.VirtualAddress,
        this.pe.OPTIONAL_HEADER.SectionAlignment,
        this.pe.OPTIONAL_HEADER.FileAlignment,
      );
    }
    return this.VirtualAddress_adj as number;
  }

  get_data(start?: number | null, length?: number | null, ignore_padding = false): Buffer {
    let offset: number;
    if (start === undefined || start === null) offset = this.get_PointerToRawData_adj();
    else offset = start - this.get_VirtualAddress_adj() + this.get_PointerToRawData_adj();
    let end: number;
    if (length !== undefined && length !== null) end = offset + length;
    else if (this.SizeOfRawData !== null) end = offset + this.SizeOfRawData;
    else end = offset;
    if (ignore_padding) end = Math.min(end, offset + this.Misc_VirtualSize);
    if (this.PointerToRawData !== null && this.SizeOfRawData !== null) {
      if (end > this.PointerToRawData + this.SizeOfRawData) end = this.PointerToRawData + this.SizeOfRawData;
    }
    return bslice(this.pe.__data__, offset, end);
  }

  get_rva_from_offset(offset: number): number {
    return offset - this.get_PointerToRawData_adj() + this.get_VirtualAddress_adj();
  }

  get_offset_from_rva(rva: number): number {
    return rva - this.get_VirtualAddress_adj() + this.get_PointerToRawData_adj();
  }

  contains_offset(offset: number): boolean {
    if (this.PointerToRawData === null) return false;
    const adj = this.get_PointerToRawData_adj();
    return adj <= offset && offset < adj + this.SizeOfRawData;
  }

  contains_rva(rva: number): boolean {
    if (this.section_min_addr !== null && this.section_max_addr !== null) {
      return this.section_min_addr <= rva && rva < this.section_max_addr;
    }
    const va_adj = this.get_VirtualAddress_adj();
    let size: number;
    if (this.pe.__data__.length - this.get_PointerToRawData_adj() < this.SizeOfRawData) size = this.Misc_VirtualSize;
    else size = Math.max(this.SizeOfRawData, this.Misc_VirtualSize);
    if (
      this.next_section_virtual_address !== null &&
      this.next_section_virtual_address > this.VirtualAddress &&
      va_adj + size > this.next_section_virtual_address
    ) {
      size = this.next_section_virtual_address - va_adj;
    }
    this.section_min_addr = va_adj;
    this.section_max_addr = va_adj + size;
    return va_adj <= rva && rva < va_adj + size;
  }

  contains(rva: number): boolean {
    return this.contains_rva(rva);
  }
}

export interface ImportData {
  pe: PE;
  struct_table: Structure;
  struct_iat: Structure | null;
  import_by_ordinal: boolean;
  ordinal: number | null;
  ordinal_offset: number;
  hint: number | null;
  name: Buffer | null;
  name_offset: number | null;
  bound: number | bigint | null;
  address: number;
  hint_name_table_rva: number | null;
  thunk_offset: number;
  thunk_rva: number | null;
}

export interface ImportDescData {
  struct: Structure;
  imports: ImportData[];
  dll: Buffer;
}

export interface ExportData {
  pe?: PE;
  ordinal: number;
  ordinal_offset?: number;
  address: number | null;
  address_offset?: number;
  name: Buffer | null;
  name_offset?: number;
  forwarder: Buffer | null;
  forwarder_offset?: number | null;
}

export interface ExportDirData {
  struct: Structure;
  symbols: ExportData[];
  name: Buffer | null;
}

/** A resource entry name, read as a length-prefixed UTF-16 string. */
export class UnicodeStringWrapperPostProcessor {
  pe: PE;
  rva_ptr: number;
  string: Buffer | null = null;
  constructor(pe: PE, rva_ptr: number) {
    this.pe = pe;
    this.rva_ptr = rva_ptr;
  }
  get_rva(): number {
    return this.rva_ptr;
  }
  toString(): string {
    return this.decode();
  }
  decode(): string {
    return this.string ? this.string.toString("utf8") : "";
  }
  render_pascal_16(): void {
    try {
      this.string = this.pe.get_string_u_at_rva(this.rva_ptr + 2, this.get_pascal_16_length());
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
    }
  }
  get_pascal_16_length(): number {
    let data: Buffer;
    try {
      data = this.pe.get_data(this.rva_ptr, 2);
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return 0;
    }
    if (data.length < 2) return 0;
    return data.readUInt16LE(0);
  }
}

export interface ResourceDataEntryData {
  struct: Structure;
  lang: number;
  sublang: number;
}

export interface ResourceDirEntryData {
  struct: Structure;
  name: UnicodeStringWrapperPostProcessor | null;
  id: number | null;
  directory?: ResourceDirData;
  data?: ResourceDataEntryData;
}

export interface ResourceDirData {
  struct: Structure;
  entries: ResourceDirEntryData[];
}

export interface RelocationData {
  struct: Structure;
  type: number;
  base_rva: number;
  rva: number;
}

export interface BaseRelocationData {
  struct: Structure;
  entries: RelocationData[];
}

export interface DebugData {
  struct: Structure;
  entry: Structure | null;
}

export interface RichHeader {
  key: Buffer;
  raw_data: Buffer;
  clear_data: Buffer;
  checksum: number;
  values: number[];
}

class AddressSet {
  private items = new Set<number | bigint>();
  min: number | bigint | null = null;
  max: number | bigint | null = null;
  has(v: number | bigint): boolean {
    return this.items.has(v);
  }
  add(v: number | bigint): void {
    this.items.add(v);
    this.min = this.min === null || v < this.min ? v : this.min;
    this.max = this.max === null || v > this.max ? v : this.max;
  }
  diff(): number {
    return this.min === null || this.max === null ? 0 : Number(BigInt(this.max) - BigInt(this.min));
  }
}

function is_valid_dos_filename(s: Buffer | null): boolean {
  if (s === null) return false;
  const allowed = Buffer.from(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'()-@^_`{}~+,.;=[]:\\/",
    "latin1",
  );
  return s.every((c) => allowed.includes(c));
}

function is_valid_function_name(s: Buffer | null, relax_allowed_characters = false): boolean {
  if (s === null) return false;
  const base = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  const extra = relax_allowed_characters ? "!\"#$%&'()*+,-./:<>?[\\]^_`{|}~@" : "._?@$()<>";
  const allowed = Buffer.from(base + extra, "latin1");
  return s.every((c) => allowed.includes(c));
}

function ordLookup(libname: Buffer, ord_val: number): Buffer | null {
  const names = ORDINAL_NAMES.get(Buffer.from(libname).toString("latin1").toLowerCase());
  if (names === undefined) return null;
  const name = names.get(ord_val);
  return Buffer.from(name === undefined ? `ord${ord_val}` : name, "latin1");
}

function asciiLower(b: Buffer): Buffer {
  return Buffer.from(b.map((c) => (c >= 0x41 && c <= 0x5a ? c + 32 : c)));
}

const toNum = (v: number | bigint): number => (typeof v === "bigint" ? Number(v) : v);

/** pefile.PE(data=..., fast_load=...) */
export class PE {
  [attribute: string]: any;
  __data__: Buffer;
  sections: SectionStructure[] = [];
  PE_TYPE: number | null = null;
  DOS_HEADER!: Structure;
  NT_HEADERS!: Structure;
  FILE_HEADER!: Structure;
  OPTIONAL_HEADER!: Structure;
  header!: Buffer;
  DIRECTORY_ENTRY_IMPORT?: ImportDescData[];
  DIRECTORY_ENTRY_EXPORT?: ExportDirData;
  DIRECTORY_ENTRY_RESOURCE?: ResourceDirData;
  DIRECTORY_ENTRY_BASERELOC?: BaseRelocationData[];
  DIRECTORY_ENTRY_DEBUG?: DebugData[];
  max_symbol_exports = MAX_SYMBOL_EXPORT_COUNT;
  max_repeated_symbol = 120;
  __structures__: Structure[] = [];
  private warnings: string[] = [];
  private _get_section_by_rva_last_used: SectionStructure | null = null;
  private total_resource_entries_count = 0;
  private total_import_symbols = 0;

  constructor(data: Uint8Array, fast_load = false) {
    this.__data__ = buf(data);
    this.__parse__(fast_load);
  }

  /** PE(data=data, fast_load=True), the form the tools use. */
  static from(data: Uint8Array): PE {
    return new PE(data, true);
  }

  get_warnings(): string[] {
    return this.warnings;
  }

  __unpack_data__(format: Format, data: Uint8Array, file_offset: number): Structure | null {
    const structure = new Structure(format, null, file_offset);
    try {
      structure.__unpack__(data);
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      this.warnings.push(`Corrupt header "${format[0]}" at file offset ${file_offset}. Exception: ${e.message}`);
      return null;
    }
    this.__structures__.push(structure);
    return structure;
  }

  private __parse__(fast_load: boolean): void {
    const data = this.__data__;
    const dos_header_data = bslice(data, 0, 64);
    if (dos_header_data.length !== 64) {
      throw new PEFormatError("Unable to read the DOS Header, possibly a truncated file.");
    }
    this.DOS_HEADER = this.__unpack_data__(IMAGE_DOS_HEADER_format, dos_header_data, 0) as Structure;
    if (this.DOS_HEADER.e_magic === IMAGE_DOSZM_SIGNATURE)
      throw new PEFormatError("Probably a ZM Executable (not a PE file).");
    if (!this.DOS_HEADER || this.DOS_HEADER.e_magic !== IMAGE_DOS_SIGNATURE)
      throw new PEFormatError("DOS Header magic not found.");
    if (this.DOS_HEADER.e_lfanew > data.length)
      throw new PEFormatError("Invalid e_lfanew value, probably not a PE file");
    const nt_headers_offset: number = this.DOS_HEADER.e_lfanew;
    const nt = this.__unpack_data__(
      IMAGE_NT_HEADERS_format,
      bslice(data, nt_headers_offset, nt_headers_offset + 8),
      nt_headers_offset,
    );
    if (!nt || !nt.Signature) throw new PEFormatError("NT Headers not found.");
    this.NT_HEADERS = nt;
    const sig16 = nt.Signature & 0xffff;
    if (sig16 === IMAGE_NE_SIGNATURE) throw new PEFormatError("Invalid NT Headers signature. Probably a NE file");
    if (sig16 === IMAGE_LE_SIGNATURE) throw new PEFormatError("Invalid NT Headers signature. Probably a LE file");
    if (sig16 === IMAGE_LX_SIGNATURE) throw new PEFormatError("Invalid NT Headers signature. Probably a LX file");
    if (sig16 === IMAGE_TE_SIGNATURE) throw new PEFormatError("Invalid NT Headers signature. Probably a TE file");
    if (nt.Signature !== IMAGE_NT_SIGNATURE) throw new PEFormatError("Invalid NT Headers signature.");
    const fh = this.__unpack_data__(
      IMAGE_FILE_HEADER_format,
      bslice(data, nt_headers_offset + 4, nt_headers_offset + 4 + 32),
      nt_headers_offset + 4,
    );
    if (!fh) throw new PEFormatError("File Header missing");
    this.FILE_HEADER = fh;
    const optional_header_offset = nt_headers_offset + 4 + fh.sizeof();
    const sections_offset = optional_header_offset + fh.SizeOfOptionalHeader;
    let opt = this.__unpack_data__(
      IMAGE_OPTIONAL_HEADER_format,
      bslice(data, optional_header_offset, optional_header_offset + 256),
      optional_header_offset,
    );
    const padded = () =>
      Buffer.concat([bslice(data, optional_header_offset, optional_header_offset + 0x200), Buffer.alloc(128)]);
    const available = bslice(data, optional_header_offset, optional_header_offset + 0x200).length;
    if (opt === null && available >= 69)
      opt = this.__unpack_data__(IMAGE_OPTIONAL_HEADER_format, padded(), optional_header_offset);
    if (opt !== null) {
      if (opt.Magic === OPTIONAL_HEADER_MAGIC_PE) this.PE_TYPE = OPTIONAL_HEADER_MAGIC_PE;
      else if (opt.Magic === OPTIONAL_HEADER_MAGIC_PE_PLUS) {
        this.PE_TYPE = OPTIONAL_HEADER_MAGIC_PE_PLUS;
        opt = this.__unpack_data__(
          IMAGE_OPTIONAL_HEADER64_format,
          bslice(data, optional_header_offset, optional_header_offset + 0x200),
          optional_header_offset,
        );
        if (opt === null && available >= 69 + 4) {
          opt = this.__unpack_data__(IMAGE_OPTIONAL_HEADER64_format, padded(), optional_header_offset);
        }
      }
    }
    if (opt === null) throw new PEFormatError("No Optional Header found, invalid PE32 or PE32+ file.");
    this.OPTIONAL_HEADER = opt;
    if (this.PE_TYPE === null)
      this.warnings.push(`Invalid type 0x${opt.Magic.toString(16).padStart(4, "0")} in Optional Header.`);
    opt.DATA_DIRECTORY = [] as Structure[];
    let offset = optional_header_offset + opt.sizeof();
    nt.FILE_HEADER = fh;
    nt.OPTIONAL_HEADER = opt;
    const count = opt.NumberOfRvaAndSizes & 0x7fffffff;
    for (let i = 0; i < count; i++) {
      if (data.length - offset === 0) break;
      let chunk: Buffer;
      if (data.length - offset < 8) chunk = Buffer.concat([bslice(data, offset), Buffer.alloc(8)]);
      else chunk = bslice(data, offset, offset + 0x100);
      const dir_entry = this.__unpack_data__(IMAGE_DATA_DIRECTORY_format, chunk, offset);
      if (dir_entry === null) break;
      if (i >= DIRECTORY_ENTRY_NAMES.length) break;
      dir_entry.name = DIRECTORY_ENTRY_NAMES[i];
      offset += dir_entry.sizeof();
      opt.DATA_DIRECTORY.push(dir_entry);
      if (offset >= optional_header_offset + opt.sizeof() + 8 * 16) break;
    }
    offset = this.parse_sections(sections_offset);
    const pointers = this.sections
      .filter((s) => s.PointerToRawData > 0)
      .map((s) => this.adjust_PointerToRawData(s.PointerToRawData));
    const lowest = pointers.length ? Math.min(...pointers) : null;
    if (!lowest || lowest < offset) this.header = bslice(data, 0, offset);
    else this.header = bslice(data, 0, lowest);
    // pefile looks up the entry point here, which also primes its last-section cache.
    if (this.get_section_by_rva(opt.AddressOfEntryPoint) !== null) this.get_offset_from_rva(opt.AddressOfEntryPoint);
    if (!fast_load) this.full_load();
  }

  full_load(): void {
    this.parse_data_directories();
  }

  adjust_PointerToRawData(val: number): number {
    return (val & ~0x1ff) >>> 0;
  }

  adjust_SectionAlignment(val: number, section_alignment: number, file_alignment: number): number {
    if (section_alignment < 0x1000) section_alignment = file_alignment;
    if (section_alignment && val % section_alignment) return section_alignment * Math.trunc(val / section_alignment);
    return val;
  }

  parse_sections(offset: number): number {
    this.sections = [];
    const data = this.__data__;
    for (let i = 0; i < this.FILE_HEADER.NumberOfSections; i++) {
      if (i >= MAX_SECTIONS) break;
      let errors = 0;
      const section = new SectionStructure(IMAGE_SECTION_HEADER_format, this);
      const section_offset = offset + section.sizeof() * i;
      section.set_file_offset(section_offset);
      const section_data = bslice(data, section_offset, section_offset + section.sizeof());
      if (section_data.filter((c) => c === 0).length === section.sizeof()) break;
      if (!section_data.length) break;
      section.__unpack__(section_data);
      this.__structures__.push(section);
      if (section.SizeOfRawData + section.PointerToRawData > data.length) errors++;
      if (this.adjust_PointerToRawData(section.PointerToRawData) > data.length) errors++;
      if (section.Misc_VirtualSize > 0x10000000) errors++;
      const opt = this.OPTIONAL_HEADER;
      if (this.adjust_SectionAlignment(section.VirtualAddress, opt.SectionAlignment, opt.FileAlignment) > 0x10000000)
        errors++;
      if (opt.FileAlignment !== 0 && section.PointerToRawData % opt.FileAlignment !== 0) errors++;
      if (errors >= 3) break;
      this.sections.push(section);
    }
    const order = this.sections.map((s, i) => ({ s, i }));
    order.sort((a, b) => a.s.VirtualAddress - b.s.VirtualAddress || a.i - b.i);
    this.sections = order.map((x) => x.s);
    this.sections.forEach((section, idx) => {
      section.next_section_virtual_address =
        idx === this.sections.length - 1 ? null : this.sections[idx + 1].VirtualAddress;
    });
    if (this.FILE_HEADER.NumberOfSections > 0 && this.sections.length) {
      return offset + this.sections[0].sizeof() * this.FILE_HEADER.NumberOfSections;
    }
    return offset;
  }

  /** parse_data_directories(directories=[...]): only the export, import, resource, debug and relocation tables. */
  parse_data_directories(directories?: number | number[] | null): void {
    const parsing: [string, (rva: number, size: number) => unknown][] = [
      ["IMAGE_DIRECTORY_ENTRY_IMPORT", (r, s) => this.parse_import_directory(r, s)],
      ["IMAGE_DIRECTORY_ENTRY_EXPORT", (r, s) => this.parse_export_directory(r, s)],
      ["IMAGE_DIRECTORY_ENTRY_RESOURCE", (r, s) => this.parse_resources_directory(r, s)],
      ["IMAGE_DIRECTORY_ENTRY_DEBUG", (r, s) => this.parse_debug_directory(r, s)],
      ["IMAGE_DIRECTORY_ENTRY_BASERELOC", (r, s) => this.parse_relocations_directory(r, s)],
      ["IMAGE_DIRECTORY_ENTRY_TLS", () => null],
      ["IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG", () => null],
      ["IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT", () => null],
      ["IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT", () => null],
      ["IMAGE_DIRECTORY_ENTRY_EXCEPTION", () => null],
    ];
    let wanted: number[] | null = null;
    if (directories !== undefined && directories !== null)
      wanted = Array.isArray(directories) ? directories : [directories];
    for (const [name, parse] of parsing) {
      const index = DIRECTORY_ENTRY[name] as number;
      if (index >= this.OPTIONAL_HEADER.DATA_DIRECTORY.length) break;
      const dir_entry: Structure = this.OPTIONAL_HEADER.DATA_DIRECTORY[index];
      if (wanted !== null && !wanted.includes(index)) continue;
      let value: unknown = null;
      if (dir_entry.VirtualAddress) {
        try {
          value = parse(dir_entry.VirtualAddress, dir_entry.Size);
        } catch (e) {
          if (!(e instanceof PEFormatError)) throw e;
          this.warnings.push(`Failed to process directory "${name}": ${e.message}`);
        }
        if (value && !(Array.isArray(value) && value.length === 0)) this[name.slice(6)] = value;
      }
    }
  }

  parse_rich_header(): RichHeader | null {
    const DANS = 0x536e6144;
    const RICH = 0x68636952;
    const data = this.__data__;
    const limit = this.OPTIONAL_HEADER.get_file_offset();
    let rich_index = data.indexOf("Rich", 0x80, "latin1");
    if (rich_index >= 0 && rich_index + 4 > limit) rich_index = -1;
    if (rich_index === -1) return null;
    let rich_data = bslice(data, 0x80, rich_index + 8);
    rich_data = bslice(rich_data, 0, 4 * Math.floor(rich_data.length / 4));
    let words: number[] = [];
    for (let i = 0; i < rich_data.length; i += 4) words.push(rich_data.readUInt32LE(i));
    const at = words.indexOf(RICH);
    if (at < 0) return null;
    if (at + 1 >= words.length) throw new PyError("list index out of range");
    const key = struct.pack("<L", words[at + 1]);
    const found = rich_data.indexOf("Rich", 0, "latin1");
    const raw_data = bslice(rich_data, 0, found);
    const clear_data = Buffer.from(raw_data.map((v, idx) => v ^ key[idx % key.length]));
    const checksum = key.readUInt32LE(0);
    if (
      (words[0] ^ checksum) >>> 0 !== DANS ||
      words[1] !== checksum ||
      words[2] !== checksum ||
      words[3] !== checksum
    ) {
      this.warnings.push("Rich Header is not in Microsoft format, possibly malformed");
    }
    const values: number[] = [];
    words = words.slice(4);
    for (let i = 0; i < Math.floor(words.length / 2); i++) {
      if (words[2 * i] === RICH) {
        if (words[2 * i + 1] !== checksum) this.warnings.push("Rich Header is malformed");
        break;
      }
      values.push((words[2 * i] ^ checksum) >>> 0, (words[2 * i + 1] ^ checksum) >>> 0);
    }
    return { key, raw_data, clear_data: Buffer.from(clear_data), checksum, values };
  }

  get_section_by_rva(rva: number): SectionStructure | null {
    if (this._get_section_by_rva_last_used !== null && this._get_section_by_rva_last_used.contains_rva(rva)) {
      return this._get_section_by_rva_last_used;
    }
    for (const section of this.sections) {
      if (section.contains_rva(rva)) {
        this._get_section_by_rva_last_used = section;
        return section;
      }
    }
    return null;
  }

  get_section_by_offset(offset: number): SectionStructure | null {
    for (const section of this.sections) if (section.contains_offset(offset)) return section;
    return null;
  }

  get_data(rva = 0, length?: number | null): Buffer {
    const s = this.get_section_by_rva(rva);
    const end = length === undefined || length === null ? undefined : rva + length;
    if (!s) {
      if (rva < this.header.length) return bslice(this.header, rva, end);
      if (rva < this.__data__.length) return bslice(this.__data__, rva, end);
      throw new PEFormatError("data at RVA can't be fetched. Corrupt header?");
    }
    return s.get_data(rva, length);
  }

  get_rva_from_offset(offset: number): number | null {
    const s = this.get_section_by_offset(offset);
    if (!s) {
      if (this.sections.length) {
        const opt = this.OPTIONAL_HEADER;
        const lowest = Math.min(
          ...this.sections.map((x) =>
            this.adjust_SectionAlignment(x.VirtualAddress, opt.SectionAlignment, opt.FileAlignment),
          ),
        );
        if (offset < lowest) return offset;
        return null;
      }
      return offset;
    }
    return s.get_rva_from_offset(offset);
  }

  get_offset_from_rva(rva: number): number {
    const s = this.get_section_by_rva(rva);
    if (!s) {
      if (rva < this.__data__.length) return rva;
      throw new PEFormatError(`data at RVA 0x${rva.toString(16)} can't be fetched`);
    }
    return s.get_offset_from_rva(rva);
  }

  get_string_at_rva(rva: number | null, max_length = MAX_STRING_LENGTH): Buffer | null {
    if (rva === null) return null;
    const s = this.get_section_by_rva(rva);
    const data = s ? s.get_data(rva, max_length) : bslice(this.__data__, rva, rva + max_length);
    const end = data.indexOf(0);
    return end >= 0 ? bslice(data, 0, end) : data;
  }

  get_string_u_at_rva(rva: number, max_length = 2 ** 16): Buffer {
    if (max_length === 0) return Buffer.alloc(0);
    this.get_data(rva, 2);
    max_length <<= 1;
    let requested = Math.min(max_length, 256);
    let data = this.get_data(rva, requested);
    let null_index = -1;
    for (;;) {
      null_index = data.indexOf("\0\0", null_index + 1, "latin1");
      if (null_index === -1) {
        const data_length = data.length;
        if (data_length < requested || data_length === max_length) {
          null_index = data.length >> 1;
          break;
        }
        data = Buffer.concat([data, this.get_data(rva + data_length, max_length - data_length)]);
        null_index = requested - 1;
        requested = max_length;
      } else if (null_index % 2 === 0) {
        null_index >>= 1;
        break;
      }
    }
    const units = bslice(data, 0, null_index * 2);
    if (units.length !== null_index * 2) throw new PyError(`unpack requires a buffer of ${null_index * 2} bytes`);
    return Buffer.from(units.toString("utf16le"), "utf8");
  }

  get_dword_from_data(data: Uint8Array, offset: number): number | null {
    if ((offset + 1) * 4 > data.length) return null;
    return buf(data).readUInt32LE(offset * 4);
  }

  get_word_from_data(data: Uint8Array, offset: number): number | null {
    if ((offset + 1) * 2 > data.length) return null;
    return buf(data).readUInt16LE(offset * 2);
  }

  get_dword_at_rva(rva: number): number | null {
    try {
      return this.get_dword_from_data(this.get_data(rva, 4), 0);
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
  }

  get_word_at_rva(rva: number): number | null {
    try {
      return this.get_word_from_data(this.get_data(rva, 2), 0);
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
  }

  /** write(): the data with every parsed structure packed back at its offset. */
  write(): Buffer {
    let file_data = Buffer.from(this.__data__);
    for (const s of this.__structures__) {
      const raw = s.__raw__;
      if (!raw) continue;
      const offset = s.get_file_offset();
      const n = file_data.length;
      const start = Math.min(offset, n);
      const stop = Math.min(offset + raw.length, n);
      if (stop - start === raw.length) file_data.set(raw, start);
      else file_data = Buffer.concat([file_data.subarray(0, start), raw, file_data.subarray(Math.max(stop, start))]);
    }
    return file_data;
  }

  generate_checksum(): number {
    this.__data__ = this.write();
    const data = this.__data__;
    const checksum_offset = this.OPTIONAL_HEADER.get_file_offset() + 0x40;
    let checksum = 0;
    const remainder = data.length % 4;
    const data_len = data.length + (remainder ? 4 - remainder : 0);
    const words = data_len / 4;
    for (let i = 0; i < words; i++) {
      if (i === Math.floor(checksum_offset / 4)) continue;
      let dword: number;
      if (i + 1 === words && remainder) {
        const tail = Buffer.concat([data.subarray(i * 4), Buffer.alloc(4 - remainder)]);
        dword = tail.readUInt32LE(0);
      } else dword = data.readUInt32LE(i * 4);
      checksum += dword;
      if (checksum >= 2 ** 32) checksum = (checksum % 2 ** 32) + Math.floor(checksum / 2 ** 32);
    }
    checksum = (checksum & 0xffff) + Math.floor(checksum / 0x10000);
    checksum = checksum + Math.floor(checksum / 0x10000);
    checksum = checksum & 0xffff;
    return checksum + data.length;
  }

  // -------------------------------------------------------------------------
  // Data directories

  parse_relocations_directory(rva: number, size: number): BaseRelocationData[] {
    const rlc_size = new Structure(IMAGE_BASE_RELOCATION_format).sizeof();
    const end = rva + size;
    const relocations: BaseRelocationData[] = [];
    while (rva < end) {
      let rlc: Structure | null;
      try {
        rlc = this.__unpack_data__(
          IMAGE_BASE_RELOCATION_format,
          this.get_data(rva, rlc_size),
          this.get_offset_from_rva(rva),
        );
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
        rlc = null;
      }
      if (!rlc) break;
      if (rlc.VirtualAddress > this.OPTIONAL_HEADER.SizeOfImage) break;
      if (rlc.SizeOfBlock > this.OPTIONAL_HEADER.SizeOfImage) break;
      const entries = this.parse_relocations(rva + rlc_size, rlc.VirtualAddress, rlc.SizeOfBlock - rlc_size);
      relocations.push({ struct: rlc, entries });
      if (!rlc.SizeOfBlock) break;
      rva += rlc.SizeOfBlock;
    }
    return relocations;
  }

  parse_relocations(data_rva: number, rva: number, size: number): RelocationData[] {
    let data: Buffer;
    let file_offset: number;
    try {
      data = this.get_data(data_rva, size);
      file_offset = this.get_offset_from_rva(data_rva);
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return [];
    }
    const entries: RelocationData[] = [];
    const seen = new Set<number>();
    for (let idx = 0; idx < Math.floor(data.length / 2); idx++) {
      const entry = this.__unpack_data__(
        IMAGE_BASE_RELOCATION_ENTRY_format,
        bslice(data, idx * 2, (idx + 1) * 2),
        file_offset,
      );
      if (!entry) break;
      const word: number = entry.Data;
      const reloc_type = word >> 12;
      const reloc_offset = word & 0x0fff;
      const key = reloc_offset * 16 + reloc_type;
      if (seen.has(key)) break;
      seen.add(key);
      entries.push({ struct: entry, type: reloc_type, base_rva: rva, rva: reloc_offset + rva });
      file_offset += entry.sizeof();
    }
    return entries;
  }

  parse_debug_directory(rva: number, size: number): DebugData[] | null {
    const dbg_size = new Structure(IMAGE_DEBUG_DIRECTORY_format).sizeof();
    const debug: DebugData[] = [];
    for (let idx = 0; idx < Math.trunc(size / dbg_size); idx++) {
      let data: Buffer;
      try {
        data = this.get_data(rva + dbg_size * idx, dbg_size);
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
        return null;
      }
      const dbg = this.__unpack_data__(
        IMAGE_DEBUG_DIRECTORY_format,
        data,
        this.get_offset_from_rva(rva + dbg_size * idx),
      );
      if (!dbg) return null;
      let dbg_type: Structure | null = null;
      if (dbg.Type === 2) {
        const off: number = dbg.PointerToRawData;
        const body = bslice(this.__data__, off, off + dbg.SizeOfData);
        const magic = bslice(body, 0, 4).toString("latin1");
        if (magic === "RSDS") {
          const fields = [
            "4s,CvSignature",
            "I,Signature_Data1",
            "H,Signature_Data2",
            "H,Signature_Data3",
            "B,Signature_Data4",
            "B,Signature_Data5",
            "6s,Signature_Data6",
            "I,Age",
          ];
          const name_size = dbg.SizeOfData - new Structure(["CV_INFO_PDB70", fields]).sizeof();
          if (name_size > 0) fields.push(`${name_size}s,PdbFileName`);
          dbg_type = this.__unpack_data__(["CV_INFO_PDB70", fields], body, off);
          if (dbg_type !== null) {
            const node = Buffer.concat([Buffer.alloc(2), dbg_type.Signature_Data6]);
            dbg_type.Signature_Data6_value = Number(node.readBigUInt64BE(0));
            const hex = (v: number, n: number) => v.toString(16).padStart(n, "0");
            dbg_type.Signature_String =
              (
                hex(dbg_type.Signature_Data1, 8) +
                hex(dbg_type.Signature_Data2, 4) +
                hex(dbg_type.Signature_Data3, 4) +
                hex(dbg_type.Signature_Data4, 2) +
                hex(dbg_type.Signature_Data5, 2) +
                dbg_type.Signature_Data6.toString("hex")
              ).toUpperCase() + dbg_type.Age.toString(16).toUpperCase();
          }
        } else if (magic === "NB10") {
          const fields = ["I,CvHeaderSignature", "I,CvHeaderOffset", "I,Signature", "I,Age"];
          const name_size = dbg.SizeOfData - new Structure(["CV_INFO_PDB20", fields]).sizeof();
          if (name_size > 0) fields.push(`${name_size}s,PdbFileName`);
          dbg_type = this.__unpack_data__(["CV_INFO_PDB20", fields], body, off);
        }
      } else if (dbg.Type === 4) {
        const off: number = dbg.PointerToRawData;
        const body = bslice(this.__data__, off, off + dbg.SizeOfData);
        const fields = ["I,DataType", "I,Length", "B,Unicode", "B,Reserved1", "H,Reserved2"];
        const partial = this.__unpack_data__(["IMAGE_DEBUG_MISC", fields], body, off);
        if (partial && (partial.Unicode === 0 || partial.Unicode === 1)) {
          const data_size = dbg.SizeOfData - new Structure(["IMAGE_DEBUG_MISC", fields]).sizeof();
          if (data_size > 0) fields.push(`${data_size}s,Data`);
          dbg_type = this.__unpack_data__(["IMAGE_DEBUG_MISC", fields], body, off);
        }
      } else if (dbg.Type === 20) {
        const off: number = dbg.PointerToRawData;
        const body = bslice(this.__data__, off, off + dbg.SizeOfData);
        dbg_type = this.__unpack_data__(["IMAGE_DEBUG_EX_DLLCHARACTERISTICS", ["I,ExDllCharacteristics"]], body, off);
        if (dbg_type === null) throw new PyError("'NoneType' object has no attribute 'ExDllCharacteristics'");
      }
      debug.push({ struct: dbg, entry: dbg_type });
    }
    return debug;
  }

  parse_resource_entry(rva: number): Structure | null {
    let data: Buffer;
    try {
      data = this.get_data(rva, new Structure(IMAGE_RESOURCE_DIRECTORY_ENTRY_format).sizeof());
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
    const resource = this.__unpack_data__(IMAGE_RESOURCE_DIRECTORY_ENTRY_format, data, this.get_offset_from_rva(rva));
    if (resource === null) return null;
    resource.NameOffset = resource.Name & 0x7fffffff;
    resource.Id = resource.Name & 0x0000ffff;
    resource.DataIsDirectory = resource.OffsetToData >>> 31;
    resource.OffsetToDirectory = resource.OffsetToData & 0x7fffffff;
    return resource;
  }

  parse_resource_data_entry(rva: number): Structure | null {
    let data: Buffer;
    try {
      data = this.get_data(rva, new Structure(IMAGE_RESOURCE_DATA_ENTRY_format).sizeof());
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
    return this.__unpack_data__(IMAGE_RESOURCE_DATA_ENTRY_format, data, this.get_offset_from_rva(rva));
  }

  parse_resources_directory(
    rva: number,
    size = 0,
    base_rva: number | null = null,
    level = 0,
    dirs: number[] | null = null,
  ): ResourceDirData | null {
    if (dirs === null) dirs = [rva];
    if (base_rva === null) base_rva = rva;
    if (level > MAX_RESOURCE_DEPTH) return null;
    let data: Buffer;
    try {
      data = this.get_data(rva, new Structure(IMAGE_RESOURCE_DIRECTORY_format).sizeof());
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
    const resource_dir = this.__unpack_data__(IMAGE_RESOURCE_DIRECTORY_format, data, this.get_offset_from_rva(rva));
    if (resource_dir === null) return null;
    const dir_entries: ResourceDirEntryData[] = [];
    rva += resource_dir.sizeof();
    const number_of_entries = resource_dir.NumberOfNamedEntries + resource_dir.NumberOfIdEntries;
    if (number_of_entries > 4096) return null;
    this.total_resource_entries_count += number_of_entries;
    if (this.total_resource_entries_count > MAX_RESOURCE_ENTRIES) return null;
    const strings_to_postprocess: UnicodeStringWrapperPostProcessor[] = [];
    let last_name_begin_end: [number, number] | null = null;
    for (let idx = 0; idx < number_of_entries; idx++) {
      const res = this.parse_resource_entry(rva);
      if (res === null) break;
      let entry_name: UnicodeStringWrapperPostProcessor | null = null;
      let entry_id: number | null = null;
      if (!(res.Name >>> 31)) entry_id = res.Name;
      else {
        const ustr_offset = base_rva + res.NameOffset;
        entry_name = new UnicodeStringWrapperPostProcessor(this, ustr_offset);
        if (last_name_begin_end && last_name_begin_end[0] < ustr_offset && last_name_begin_end[1] >= ustr_offset) {
          strings_to_postprocess.pop();
          break;
        }
        last_name_begin_end = [ustr_offset, ustr_offset + entry_name.get_pascal_16_length()];
        strings_to_postprocess.push(entry_name);
      }
      if (res.DataIsDirectory) {
        if (dirs.includes(base_rva + res.OffsetToDirectory)) break;
        const entry_directory = this.parse_resources_directory(
          base_rva + res.OffsetToDirectory,
          size - (rva - base_rva),
          base_rva,
          level + 1,
          [...dirs, base_rva + res.OffsetToDirectory],
        );
        if (!entry_directory) break;
        if (entry_id === RT_STRING) {
          // pefile decodes the string tables here; the tools read none of them.
        }
        dir_entries.push({ struct: res, name: entry_name, id: entry_id, directory: entry_directory });
      } else {
        const data_struct = this.parse_resource_data_entry(base_rva + res.OffsetToDirectory);
        if (data_struct) {
          const entry_data: ResourceDataEntryData = {
            struct: data_struct,
            lang: res.Name & 0x3ff,
            sublang: res.Name >>> 10,
          };
          dir_entries.push({ struct: res, name: entry_name, id: entry_id, data: entry_data });
        } else break;
      }
      if (level === 0 && res.Id === RT_VERSION) {
        // pefile parses the version resource into VS_VERSIONINFO here; the tools read none of it.
      }
      rva += res.sizeof();
    }
    for (const s of strings_to_postprocess) s.render_pascal_16();
    return { struct: resource_dir, entries: dir_entries };
  }

  parse_export_directory(rva: number, size: number): ExportDirData | null {
    let export_dir: Structure | null;
    try {
      export_dir = this.__unpack_data__(
        IMAGE_EXPORT_DIRECTORY_format,
        this.get_data(rva, new Structure(IMAGE_EXPORT_DIRECTORY_format).sizeof()),
        this.get_offset_from_rva(rva),
      );
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
    if (!export_dir) return null;
    const dir = export_dir;
    const length_until_eof = (r: number) => this.__data__.length - this.get_offset_from_rva(r);
    let address_of_names: Buffer;
    let address_of_name_ordinals: Buffer;
    let address_of_functions: Buffer;
    try {
      address_of_names = this.get_data(
        dir.AddressOfNames,
        Math.min(length_until_eof(dir.AddressOfNames), dir.NumberOfNames * 4),
      );
      address_of_name_ordinals = this.get_data(
        dir.AddressOfNameOrdinals,
        Math.min(length_until_eof(dir.AddressOfNameOrdinals), dir.NumberOfNames * 4),
      );
      address_of_functions = this.get_data(
        dir.AddressOfFunctions,
        Math.min(length_until_eof(dir.AddressOfFunctions), dir.NumberOfFunctions * 4),
      );
    } catch (e) {
      if (!(e instanceof PEFormatError)) throw e;
      return null;
    }
    const exports: ExportData[] = [];
    let max_failed = 10;
    let section = this.get_section_by_rva(dir.AddressOfNames);
    let safety_boundary = this.__data__.length;
    if (section) safety_boundary = section.VirtualAddress + section.get_data().length - dir.AddressOfNames;
    let symbol_counts = new Map<string, number>();
    let completed = true;
    const names_limit = Math.min(dir.NumberOfNames, Math.trunc(safety_boundary / 4));
    for (let i = 0; i < names_limit; i++) {
      const symbol_ordinal = this.get_word_from_data(address_of_name_ordinals, i);
      let symbol_address: number | null;
      if (symbol_ordinal !== null && symbol_ordinal * 4 < address_of_functions.length) {
        symbol_address = this.get_dword_from_data(address_of_functions, symbol_ordinal);
      } else return null;
      if (symbol_address === null || symbol_address === 0) continue;
      let forwarder_str: Buffer | null;
      let forwarder_offset: number | null;
      if (symbol_address >= rva && symbol_address < rva + size) {
        forwarder_str = this.get_string_at_rva(symbol_address);
        try {
          forwarder_offset = this.get_offset_from_rva(symbol_address);
        } catch (e) {
          if (!(e instanceof PEFormatError)) throw e;
          continue;
        }
      } else {
        forwarder_str = null;
        forwarder_offset = null;
      }
      const symbol_name_address = this.get_dword_from_data(address_of_names, i);
      if (symbol_name_address === null) {
        max_failed -= 1;
        if (max_failed <= 0) {
          completed = false;
          break;
        }
      }
      const symbol_name = this.get_string_at_rva(symbol_name_address, MAX_SYMBOL_NAME_LENGTH);
      if (!is_valid_function_name(symbol_name, true)) {
        completed = false;
        break;
      }
      let symbol_name_offset: number;
      try {
        symbol_name_offset = this.get_offset_from_rva(symbol_name_address as number);
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
        max_failed -= 1;
        if (max_failed <= 0) {
          completed = false;
          break;
        }
        try {
          symbol_name_offset = this.get_offset_from_rva(symbol_name_address as number);
        } catch (e2) {
          if (!(e2 instanceof PEFormatError)) throw e2;
          max_failed -= 1;
          if (max_failed <= 0) {
            completed = false;
            break;
          }
          continue;
        }
      }
      const key = `${(symbol_name as Buffer).toString("hex")}:${symbol_address}`;
      symbol_counts.set(key, (symbol_counts.get(key) ?? 0) + 1);
      if ((symbol_counts.get(key) as number) > 10) break;
      else if (symbol_counts.size > this.max_symbol_exports) break;
      exports.push({
        pe: this,
        ordinal: dir.Base + symbol_ordinal,
        ordinal_offset: this.get_offset_from_rva(dir.AddressOfNameOrdinals + 2 * i),
        address: symbol_address,
        address_offset: this.get_offset_from_rva(dir.AddressOfFunctions + 4 * symbol_ordinal),
        name: symbol_name,
        name_offset: symbol_name_offset,
        forwarder: forwarder_str,
        forwarder_offset,
      });
    }
    const ordinals = new Set(exports.map((e) => e.ordinal));
    max_failed = 10;
    section = this.get_section_by_rva(dir.AddressOfFunctions);
    safety_boundary = this.__data__.length;
    if (section) safety_boundary = section.VirtualAddress + section.get_data().length - dir.AddressOfFunctions;
    symbol_counts = new Map();
    completed = true;
    const functions_limit = Math.min(dir.NumberOfFunctions, Math.trunc(safety_boundary / 4));
    for (let idx = 0; idx < functions_limit; idx++) {
      if (ordinals.has(idx + dir.Base)) continue;
      const symbol_address = this.get_dword_from_data(address_of_functions, idx);
      if (symbol_address === null) {
        max_failed -= 1;
        if (max_failed <= 0) {
          completed = false;
          break;
        }
      }
      if (symbol_address === 0) continue;
      let forwarder_str: Buffer | null = null;
      if (symbol_address !== null && symbol_address >= rva && symbol_address < rva + size) {
        forwarder_str = this.get_string_at_rva(symbol_address);
      }
      const key = String(symbol_address);
      symbol_counts.set(key, (symbol_counts.get(key) ?? 0) + 1);
      if ((symbol_counts.get(key) as number) > this.max_repeated_symbol) break;
      else if (symbol_counts.size > this.max_symbol_exports) break;
      exports.push({ ordinal: dir.Base + idx, address: symbol_address, name: null, forwarder: forwarder_str });
    }
    if (!completed) return null;
    if (!exports.length && dir.all_zeroes()) return null;
    return { struct: dir, symbols: exports, name: this.get_string_at_rva(dir.Name) };
  }

  get_import_table(rva: number, max_length: number | null = null): Structure[] | null {
    const table: Structure[] = [];
    const wide = this.PE_TYPE === OPTIONAL_HEADER_MAGIC_PE_PLUS;
    const format = wide ? IMAGE_THUNK_DATA64_format : IMAGE_THUNK_DATA_format;
    const expected_size = new Structure(format).sizeof();
    const MAX_ADDRESS_SPREAD = 128 * 2 ** 20;
    const ADDR_4GB = 2 ** 32;
    let repeated_address = 0;
    const set64 = new AddressSet();
    const set32 = new AddressSet();
    const start_rva = rva;
    while (rva) {
      if (max_length !== null && rva >= start_rva + max_length) break;
      if (this.total_import_symbols > MAX_IMPORT_SYMBOLS) break;
      this.total_import_symbols += 1;
      if (repeated_address >= 15) return [];
      if (set32.diff() > MAX_ADDRESS_SPREAD) return [];
      if (set64.diff() > MAX_ADDRESS_SPREAD) return [];
      let data: Buffer | null = null;
      try {
        data = this.get_data(rva, expected_size);
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
      }
      if (data === null || data.length !== expected_size) return null;
      const thunk_data = this.__unpack_data__(format, data, this.get_offset_from_rva(rva));
      if (thunk_data && thunk_data.AddressOfData >= start_rva && thunk_data.AddressOfData <= rva) break;
      if (thunk_data && thunk_data.AddressOfData) {
        const addr = thunk_data.AddressOfData;
        const isOrdinal = wide
          ? (BigInt(addr) & IMAGE_ORDINAL_FLAG64) !== 0n
          : (toNum(addr) & IMAGE_ORDINAL_FLAG) !== 0;
        if (isOrdinal) {
          if (Number(BigInt(addr) & 0x7fffffffn) > 0xffff) return [];
        } else {
          const the_set = toNum(addr) >= ADDR_4GB ? set64 : set32;
          if (the_set.has(addr)) repeated_address += 1;
          the_set.add(addr);
        }
      }
      if (!thunk_data || thunk_data.all_zeroes()) break;
      rva += thunk_data.sizeof();
      table.push(thunk_data);
    }
    return table;
  }

  parse_imports(
    original_first_thunk: number,
    first_thunk: number,
    _forwarder_chain: number,
    max_length: number | null = null,
  ): ImportData[] | null {
    const imported: ImportData[] = [];
    const ilt = this.get_import_table(original_first_thunk, max_length);
    const iat = this.get_import_table(first_thunk, max_length);
    if ((!iat || iat.length === 0) && (!ilt || ilt.length === 0)) return [];
    let table: Structure[];
    if (ilt && ilt.length) table = ilt;
    else if (iat && iat.length) table = iat;
    else return null;
    const wide = this.PE_TYPE === OPTIONAL_HEADER_MAGIC_PE_PLUS;
    const imp_offset = wide ? 8 : 4;
    let num_invalid = 0;
    for (let idx = 0; idx < table.length; idx++) {
      const tbl_entry = table[idx];
      let imp_ord: number | null = null;
      let imp_hint: number | null = null;
      let imp_name: Buffer | null = null;
      let name_offset: number | null = null;
      let hint_name_table_rva: number | null = null;
      let import_by_ordinal = false;
      let thunk_offset = 0;
      let thunk_rva: number | null = null;
      const aod = tbl_entry.AddressOfData;
      if (aod) {
        const isOrdinal = wide ? (BigInt(aod) & IMAGE_ORDINAL_FLAG64) !== 0n : (toNum(aod) & IMAGE_ORDINAL_FLAG) !== 0;
        if (isOrdinal) {
          import_by_ordinal = true;
          imp_ord = Number(BigInt(aod) & 0xffffn);
        } else {
          try {
            hint_name_table_rva = Number(BigInt(aod) & (wide ? 0x7fffffffffffffffn : 0x7fffffffn));
            const d = this.get_data(hint_name_table_rva, 2);
            imp_hint = this.get_word_from_data(d, 0);
            imp_name = this.get_string_at_rva(toNum(aod) + 2, MAX_IMPORT_NAME_LENGTH);
            if (!is_valid_function_name(imp_name)) imp_name = Buffer.from("*invalid*", "latin1");
            name_offset = this.get_offset_from_rva(toNum(aod) + 2);
          } catch (e) {
            if (!(e instanceof PEFormatError)) throw e;
          }
        }
        thunk_offset = tbl_entry.get_file_offset();
        thunk_rva = this.get_rva_from_offset(thunk_offset);
      }
      const imp_address = first_thunk + toNum(this.OPTIONAL_HEADER.ImageBase) + idx * imp_offset;
      let struct_iat: Structure | null = null;
      let imp_bound: number | bigint | null = null;
      if (iat && ilt && idx < ilt.length && idx < iat.length && ilt[idx].AddressOfData !== iat[idx].AddressOfData) {
        imp_bound = iat[idx].AddressOfData;
        struct_iat = iat[idx];
      }
      if (imp_ord === null && imp_name === null) throw new PEFormatError("Invalid entries, aborting parsing.");
      if (imp_name !== null && imp_name.toString("latin1") === "*invalid*") {
        if (num_invalid > 1000 && num_invalid === idx)
          throw new PEFormatError("Too many invalid names, aborting parsing.");
        num_invalid += 1;
        continue;
      }
      if (imp_ord || (imp_name !== null && imp_name.length)) {
        imported.push({
          pe: this,
          struct_table: tbl_entry,
          struct_iat,
          import_by_ordinal,
          ordinal: imp_ord,
          ordinal_offset: tbl_entry.get_file_offset(),
          hint: imp_hint,
          name: imp_name,
          name_offset,
          bound: imp_bound,
          address: imp_address,
          hint_name_table_rva,
          thunk_offset,
          thunk_rva,
        });
      }
    }
    return imported;
  }

  parse_import_directory(rva: number, _size: number): ImportDescData[] {
    const import_descs: ImportDescData[] = [];
    let error_count = 0;
    const desc_size = new Structure(IMAGE_IMPORT_DESCRIPTOR_format).sizeof();
    for (;;) {
      let data: Buffer;
      try {
        data = this.get_data(rva, desc_size);
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
        break;
      }
      const file_offset = this.get_offset_from_rva(rva);
      const import_desc = this.__unpack_data__(IMAGE_IMPORT_DESCRIPTOR_format, data, file_offset);
      if (!import_desc || import_desc.all_zeroes()) break;
      rva += import_desc.sizeof();
      let max_len = this.__data__.length - file_offset;
      if (rva > import_desc.OriginalFirstThunk || rva > import_desc.FirstThunk) {
        max_len = Math.max(rva - import_desc.OriginalFirstThunk, rva - import_desc.FirstThunk);
      }
      let import_data: ImportData[] | null = [];
      try {
        import_data = this.parse_imports(
          import_desc.OriginalFirstThunk,
          import_desc.FirstThunk,
          import_desc.ForwarderChain,
          max_len,
        );
      } catch (e) {
        if (!(e instanceof PEFormatError)) throw e;
      }
      if (error_count > 5) break;
      if (!import_data || !import_data.length) {
        error_count += 1;
        continue;
      }
      let dll = this.get_string_at_rva(import_desc.Name, MAX_DLL_LENGTH);
      if (!is_valid_dos_filename(dll)) dll = Buffer.from("*invalid*", "latin1");
      if (dll && dll.length) {
        for (const symbol of import_data) {
          if (symbol.name === null) {
            const funcname = ordLookup(asciiLower(dll), symbol.ordinal as number);
            if (funcname && funcname.length) symbol.name = funcname;
          }
        }
        import_descs.push({ struct: import_desc, imports: import_data, dll });
      }
    }
    return import_descs;
  }
}
