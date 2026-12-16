// Read-only Authenticode checks of a PE32 image: the PKCS #7 SignedData in the
// certificate table, the image digest it records, the signer's signature over
// its authenticated attributes and the PKCS #9 counter-signature. The names and
// flag values follow LIEF's lief.PE API, which these checks replace.

import {
  constants,
  createHash,
  createPublicKey,
  publicDecrypt,
  verify as cryptoVerify,
  type KeyObject,
} from "node:crypto";

export const VERIFICATION_FLAGS = {
  OK: 0,
  INVALID_SIGNER: 1,
  UNSUPPORTED_ALGORITHM: 2,
  INCONSISTENT_DIGEST_ALGORITHM: 4,
  CERT_NOT_FOUND: 8,
  CORRUPTED_CONTENT_INFO: 16,
  CORRUPTED_AUTH_DATA: 32,
  MISSING_PKCS9_MESSAGE_DIGEST: 64,
  BAD_DIGEST: 128,
  BAD_SIGNATURE: 256,
  NO_SIGNATURE: 512,
  CERT_EXPIRED: 1024,
  CERT_FUTURE: 2048,
} as const;

export const VERIFICATION_CHECKS = {
  DEFAULT: 1,
  HASH_ONLY: 2,
  LIFETIME_SIGNING: 4,
  SKIP_CERT_TIME: 8,
} as const;

export const Signature = { VERIFICATION_FLAGS, VERIFICATION_CHECKS };

// ---------------------------------------------------------------------------
// DER

interface Tlv {
  tag: number;
  /** Offset of the tag byte in the source. */
  start: number;
  /** Offset of the value. */
  body: number;
  /** Offset after the value. */
  end: number;
}

class DerError extends Error {}

function readTlv(data: Buffer, pos: number, limit = data.length): Tlv {
  if (pos + 2 > limit) throw new DerError("truncated DER");
  const tag = data[pos];
  if ((tag & 0x1f) === 0x1f) throw new DerError("multi-byte DER tag");
  let len = data[pos + 1];
  let body = pos + 2;
  if (len & 0x80) {
    const n = len & 0x7f;
    if (n === 0 || n > 4 || body + n > limit) throw new DerError("unsupported DER length");
    len = 0;
    for (let i = 0; i < n; i++) len = len * 256 + data[body + i];
    body += n;
  }
  const end = body + len;
  if (end > limit) throw new DerError("DER value past its container");
  return { tag, start: pos, body, end };
}

/**
 * The elements of a constructed value. As in LIEF's stream reader, an element is
 * bounded by the data, not by its container's length.
 */
function children(data: Buffer, t: Tlv): Tlv[] {
  const out: Tlv[] = [];
  let p = t.body;
  while (p < t.end) {
    const c = readTlv(data, p);
    out.push(c);
    p = c.end;
  }
  return out;
}

/** The elements of a constructed value inside a certificate, each within its container. */
function strictChildren(data: Buffer, t: Tlv): Tlv[] {
  const out: Tlv[] = [];
  let p = t.body;
  while (p < t.end) {
    const c = readTlv(data, p, t.end);
    out.push(c);
    p = c.end;
  }
  return out;
}

function expect(t: Tlv | undefined, tag: number): Tlv {
  if (!t || t.tag !== tag) throw new DerError(`expected DER tag ${tag.toString(16)}`);
  return t;
}

function oid(data: Buffer, t: Tlv): string {
  expect(t, 0x06);
  const b = data.subarray(t.body, t.end);
  const parts: number[] = [];
  let v = 0;
  for (let i = 0; i < b.length; i++) {
    v = v * 128 + (b[i] & 0x7f);
    if (!(b[i] & 0x80)) {
      if (!parts.length) parts.push(v < 80 ? Math.floor(v / 40) : 2, v < 80 ? v % 40 : v - 80);
      else parts.push(v);
      v = 0;
    }
  }
  return parts.join(".");
}

const value = (data: Buffer, t: Tlv) => Buffer.from(data.subarray(t.body, t.end));
const whole = (data: Buffer, t: Tlv) => Buffer.from(data.subarray(t.start, t.end));

const DIGESTS: Record<string, string> = {
  "1.2.840.113549.2.5": "md5",
  "1.3.14.3.2.26": "sha1",
  "2.16.840.1.101.3.4.2.1": "sha256",
  "2.16.840.1.101.3.4.2.2": "sha384",
  "2.16.840.1.101.3.4.2.3": "sha512",
};

/** The DER prefix of a PKCS #1 DigestInfo for each digest. */
const DIGEST_INFO: Record<string, string> = {
  md5: "3020300c06082a864886f70d020505000410",
  sha1: "3021300906052b0e03021a05000414",
  sha256: "3031300d060960864801650304020105000420",
  sha384: "3041300d060960864801650304020205000430",
  sha512: "3051300d060960864801650304020305000440",
};

const OID_SIGNED_DATA = "1.2.840.113549.1.7.2";
const OID_MESSAGE_DIGEST = "1.2.840.113549.1.9.4";
const OID_SIGNING_TIME = "1.2.840.113549.1.9.5";
const OID_COUNTER_SIGNATURE = "1.2.840.113549.1.9.6";
const OID_SPC_INDIRECT_DATA = "1.3.6.1.4.1.311.2.1.4";
const OID_SPC_PE_IMAGE_DATA = "1.3.6.1.4.1.311.2.1.15";
const OID_CONTENT_TYPE = "1.2.840.113549.1.9.3";
const OID_PKCS7_DATA = "1.2.840.113549.1.7.1";

/** A time as [year, month, day, hour, minute, second], the way LIEF reports it. */
type Time = [number, number, number, number, number, number];

function readTime(data: Buffer, t: Tlv): Time {
  const s = data.subarray(t.body, t.end).toString("latin1");
  let m: RegExpExecArray | null;
  if (t.tag === 0x17 && (m = /^(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})?Z$/.exec(s))) {
    const yy = Number(m[1]);
    const t: Time = [yy < 50 ? 2000 + yy : 1900 + yy, +m[2], +m[3], +m[4], +m[5], +(m[6] ?? 0)];
    if (validTime(t)) return t;
  }
  if (t.tag === 0x18 && (m = /^(\d{4})(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})?(?:\.\d+)?Z$/.exec(s))) {
    const t: Time = [+m[1], +m[2], +m[3], +m[4], +m[5], +(m[6] ?? 0)];
    if (validTime(t)) return t;
  }
  throw new DerError("unsupported time");
}

function validTime(t: Time): boolean {
  const [y, mo, d, h, mi, sec] = t;
  const days = [31, y % 4 === 0 && (y % 100 !== 0 || y % 400 === 0) ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
  return mo >= 1 && mo <= 12 && d >= 1 && d <= days[mo - 1] && h < 24 && mi < 60 && sec < 60;
}

function timeCmp(a: Time, b: Time): number {
  for (let i = 0; i < 6; i++) if (a[i] !== b[i]) return a[i] < b[i] ? -1 : 1;
  return 0;
}

function now(): Time {
  const d = new Date();
  return [
    d.getUTCFullYear(),
    d.getUTCMonth() + 1,
    d.getUTCDate(),
    d.getUTCHours(),
    d.getUTCMinutes(),
    d.getUTCSeconds(),
  ];
}

// ---------------------------------------------------------------------------
// The structure checks an X.509 parser makes before it accepts a certificate

/** The string types a name attribute may use. */
const NAME_VALUE_TAGS = new Set([0x1e, 0x0c, 0x14, 0x13, 0x16, 0x1c, 0x03]);

/** Name: SEQUENCE OF non-empty SET OF { OID, string }. */
function checkName(data: Buffer, t: Tlv): void {
  for (const rdn of strictChildren(data, expect(t, 0x30))) {
    const atvs = strictChildren(data, expect(rdn, 0x31));
    if (!atvs.length) throw new DerError("empty relative name");
    for (const atv of atvs) {
      const parts = strictChildren(data, expect(atv, 0x30));
      if (parts.length !== 2) throw new DerError("bad name attribute");
      oid(data, parts[0]);
      if (!NAME_VALUE_TAGS.has(parts[1].tag)) throw new DerError("bad name value");
    }
  }
}

const RSA_SIGNATURES = new Set([
  "1.2.840.113549.1.1.4",
  "1.2.840.113549.1.1.5",
  "1.2.840.113549.1.1.11",
  "1.2.840.113549.1.1.12",
  "1.2.840.113549.1.1.13",
  "1.2.840.113549.1.1.14",
  "1.3.14.3.2.29",
]);
const ECDSA_SIGNATURES = new Set([
  "1.2.840.10045.4.1",
  "1.2.840.10045.4.3.1",
  "1.2.840.10045.4.3.2",
  "1.2.840.10045.4.3.3",
  "1.2.840.10045.4.3.4",
]);

function checkSignatureAlgorithm(data: Buffer, t: Tlv): void {
  const [id, params, ...rest] = strictChildren(data, expect(t, 0x30));
  const name = oid(data, id);
  if (rest.length) throw new DerError("bad signature algorithm");
  if (RSA_SIGNATURES.has(name)) {
    if (params && (params.tag !== 0x05 || params.end !== params.body)) throw new DerError("bad RSA parameters");
  } else if (ECDSA_SIGNATURES.has(name)) {
    if (params) throw new DerError("bad ECDSA parameters");
  } else throw new DerError("unknown signature algorithm");
}

/**
 * The public key: an RSA key has NULL parameters, an odd modulus of whole bytes
 * and an odd exponent from 3 below the modulus.
 */
function checkPublicKey(data: Buffer, spki: Tlv): void {
  const [algorithm, key, ...more] = strictChildren(data, expect(spki, 0x30));
  const [id, params, ...rest] = strictChildren(data, expect(algorithm, 0x30));
  expect(key, 0x03);
  if (more.length || key.end - key.body < 1 || data[key.body] !== 0) throw new DerError("bad public key");
  if (oid(data, id) !== "1.2.840.113549.1.1.1") return;
  if (rest.length || (params && (params.tag !== 0x05 || params.end !== params.body))) {
    throw new DerError("bad RSA key parameters");
  }
  const inner = readTlv(data, key.body + 1, key.end);
  if (inner.end !== key.end) throw new DerError("bad RSA key");
  const [n, e, ...extra] = strictChildren(data, expect(inner, 0x30));
  if (extra.length) throw new DerError("bad RSA key");
  const integer = (t: Tlv) => BigInt("0x" + (value(data, expect(t, 0x02)).toString("hex") || "0"));
  const N = integer(n);
  const E = integer(e);
  const bits = N.toString(2).length;
  if (N % 2n === 0n || E % 2n === 0n || E < 3n || E >= N || bits < 128 || bits % 8 !== 0) {
    throw new DerError("bad RSA key");
  }
}

function onlyChildren(data: Buffer, t: Tlv, tag: number, nonEmpty = true): Tlv[] {
  const c = strictChildren(data, expect(t, tag));
  if (nonEmpty && !c.length) throw new DerError("empty sequence");
  return c;
}

/** GeneralNames: context-specific entries; a directory name holds a valid Name. */
function checkGeneralNames(data: Buffer, names: Tlv[]): void {
  for (const c of names) {
    if ((c.tag & 0xc0) !== 0x80) throw new DerError("bad general name");
    if (c.tag === 0xa4) {
      const inner = strictChildren(data, c);
      if (inner.length !== 1) throw new DerError("bad directory name");
      checkName(data, inner[0]);
    }
  }
}

function checkBitString(data: Buffer, t: Tlv): void {
  expect(t, 0x03);
  if (t.end - t.body < 1 || data[t.body] > 7) throw new DerError("bad bit string");
}

/** The extension contents a parser reads, each filling its OCTET STRING exactly. */
const EXTENSIONS: Record<string, (data: Buffer, t: Tlv) => void> = {
  "2.5.29.19": (data, t) => {
    const c = strictChildren(data, expect(t, 0x30));
    let i = 0;
    if (c[i]?.tag === 0x01) i++;
    if (c[i]?.tag === 0x02) i++;
    if (i !== c.length) throw new DerError("bad basic constraints");
  },
  "2.5.29.15": checkBitString,
  "2.16.840.1.113730.1.1": checkBitString,
  "2.5.29.37": (data, t) => {
    for (const c of onlyChildren(data, t, 0x30)) oid(data, c);
  },
  "2.5.29.17": (data, t) => checkGeneralNames(data, onlyChildren(data, t, 0x30)),
  "2.5.29.32": (data, t) => {
    for (const p of onlyChildren(data, t, 0x30)) {
      const f = strictChildren(data, expect(p, 0x30));
      oid(data, f[0]);
      if (f.length > 2 || (f[1] && f[1].tag !== 0x30)) throw new DerError("bad policy");
    }
  },
  "2.5.29.14": (data, t) => {
    expect(t, 0x04);
  },
  "2.5.29.35": (data, t) => {
    const f = strictChildren(data, expect(t, 0x30));
    let i = 0;
    if (f[i]?.tag === 0x80) i++;
    if (f[i]?.tag === 0xa1) checkGeneralNames(data, strictChildren(data, f[i++]));
    if (f[i]?.tag === 0x82) i++;
    if (i !== f.length) throw new DerError("bad authority key identifier");
  },
};

function checkExtensions(data: Buffer, t: Tlv): void {
  const seen = new Set<string>();
  for (const ext of onlyChildren(data, t, 0x30)) {
    const f = strictChildren(data, expect(ext, 0x30));
    const name = oid(data, f[0]);
    let i = 1;
    let critical = false;
    if (f[i]?.tag === 0x01) {
      if (f[i].end - f[i].body !== 1) throw new DerError("bad boolean");
      critical = data[f[i].body] !== 0;
      i++;
    }
    const octets = expect(f[i++], 0x04);
    if (i !== f.length) throw new DerError("bad extension");
    const parser = EXTENSIONS[name];
    if (!parser) {
      if (critical) throw new DerError("unsupported critical extension");
      continue;
    }
    if (seen.has(name)) throw new DerError("duplicate extension");
    seen.add(name);
    const inner = readTlv(data, octets.body, octets.end);
    if (inner.end !== octets.end) throw new DerError("extension length mismatch");
    parser(data, inner);
  }
}

// ---------------------------------------------------------------------------
// Certificates and signers

export class x509 {
  raw: Buffer;
  serial: Buffer;
  issuer: Buffer;
  subject: Buffer;
  valid_from: Time;
  valid_to: Time;
  private spki: Buffer;
  private key?: KeyObject;

  constructor(data: Buffer, t: Tlv) {
    this.raw = whole(data, t);
    const outer = strictChildren(data, expect(t, 0x30));
    if (outer.length !== 3) throw new DerError("bad certificate");
    const tbs = expect(outer[0], 0x30);
    const f = strictChildren(data, tbs);
    let i = 0;
    if (f[i]?.tag === 0xa0) {
      const v = strictChildren(data, f[i++]);
      if (v.length !== 1 || v[0].tag !== 0x02 || v[0].end - v[0].body !== 1 || data[v[0].body] > 2) {
        throw new DerError("bad version");
      }
    }
    this.serial = value(data, expect(f[i++], 0x02));
    const algorithm = f[i++];
    checkSignatureAlgorithm(data, algorithm);
    if (!whole(data, algorithm).equals(whole(data, outer[1]))) throw new DerError("signature algorithm mismatch");
    // The signature value is whole bytes: no unused bits.
    checkBitString(data, outer[2]);
    if (data[outer[2].body] !== 0) throw new DerError("bad signature value");
    this.issuer = whole(data, expect(f[i], 0x30));
    checkName(data, f[i++]);
    const validity = strictChildren(data, expect(f[i++], 0x30));
    if (validity.length !== 2) throw new DerError("bad validity");
    this.valid_from = readTime(data, validity[0]);
    this.valid_to = readTime(data, validity[1]);
    this.subject = whole(data, expect(f[i], 0x30));
    checkName(data, f[i++]);
    this.spki = whole(data, expect(f[i], 0x30));
    checkPublicKey(data, f[i++]);
    if (f[i]?.tag === 0xa1) i++;
    if (f[i]?.tag === 0xa2) i++;
    if (f[i]?.tag === 0xa3) {
      const ext = strictChildren(data, f[i++]);
      if (ext.length !== 1) throw new DerError("bad extensions");
      checkExtensions(data, ext[0]);
    }
    if (i !== f.length) throw new DerError("trailing certificate fields");
  }

  /** The certificate, or null when it does not parse. */
  static parse(data: Buffer, t: Tlv): x509 | null {
    try {
      const cert = new x509(data, t);
      cert.publicKey();
      return cert;
    } catch {
      return null;
    }
  }

  publicKey(): KeyObject {
    this.key ??= createPublicKey({ key: this.spki, format: "der", type: "spki" });
    return this.key;
  }

  /**
   * Verify a signature over `signed` made with this certificate's key. An RSA
   * signature may hold the DigestInfo or, as early timestamp signers made it,
   * the bare digest.
   */
  check_signature(signed: Buffer, signature: Buffer, digest: string): boolean {
    let key: KeyObject;
    try {
      key = this.publicKey();
    } catch {
      return false;
    }
    if (key.asymmetricKeyType !== "rsa") {
      try {
        return cryptoVerify(digest, signed, key, signature);
      } catch {
        return false;
      }
    }
    // As mbedtls_pk_verify: the first modulus-length bytes are the signature;
    // bytes after them are reported apart and do not fail the check.
    const length = Math.ceil((key.asymmetricKeyDetails?.modulusLength ?? 0) / 8);
    if (signature.length < length) return false;
    let payload: Buffer;
    try {
      payload = publicDecrypt({ key, padding: constants.RSA_PKCS1_PADDING }, signature.subarray(0, length));
    } catch {
      return false;
    }
    const h = hash(signed, digest);
    const info = DIGEST_INFO[digest];
    return (info !== undefined && payload.equals(Buffer.concat([Buffer.from(info, "hex"), h]))) || payload.equals(h);
  }

  is_too_old(): boolean {
    return timeCmp(now(), this.valid_to) > 0;
  }

  is_too_young(): boolean {
    return timeCmp(now(), this.valid_from) < 0;
  }
}

export interface Attribute {
  type: string;
  values: Tlv[];
  /** The end of the attribute's value set. */
  end: number;
}

export class SignerInfo {
  issuer: Buffer;
  serial_number: Buffer;
  digest_algorithm: string | null;
  digest_algorithm_oid: string;
  encrypted_digest: Buffer;
  /** The authenticated attributes as signed: a SET OF, tag 0x31. */
  raw_auth_data: Buffer | null;
  authenticated_attributes: Attribute[];
  unauthenticated_attributes: Attribute[];
  private data: Buffer;
  private certs: x509[];

  /**
   * The fields in sequence, each starting where the previous one ended. A
   * counter-signer is read within its attribute (`limit`), a signer within the data.
   */
  constructor(data: Buffer, t: Tlv, certs: x509[], limit = data.length) {
    this.data = data;
    this.certs = certs;
    const read = (at: number) => readTlv(data, at, limit);
    expect(t, 0x30);
    const version = expect(read(t.body), 0x02);
    if (version.end - version.body !== 1 || data[version.body] !== 1) throw new DerError("signer version is not 1");
    const ias = expect(read(version.end), 0x30);
    const issuer = expect(read(ias.body), 0x30);
    this.issuer = whole(data, issuer);
    checkName(data, issuer);
    const serial = expect(read(issuer.end), 0x02);
    this.serial_number = value(data, serial);
    const algorithm = read(serial.end);
    this.digest_algorithm_oid = digestAlgorithm(data, algorithm);
    this.digest_algorithm = DIGESTS[this.digest_algorithm_oid] ?? null;
    this.raw_auth_data = null;
    this.authenticated_attributes = [];
    let next = read(algorithm.end);
    if (next.tag === 0xa0) {
      const raw = whole(data, next);
      raw[0] = 0x31;
      this.raw_auth_data = raw;
      this.authenticated_attributes = attributes(data, next, limit);
      next = read(next.end);
    }
    const encryption = strictChildren(data, expect(next, 0x30));
    oid(data, encryption[0]);
    const params = encryption[1];
    if (encryption.length > 2 || (params && (params.tag !== 0x05 || params.end !== params.body))) {
      throw new DerError("bad digest encryption algorithm");
    }
    const digest = expect(read(next.end), 0x04);
    this.encrypted_digest = value(data, digest);
    this.unauthenticated_attributes = [];
    if (digest.end < t.end && data[digest.end] === 0xa1) {
      // Unauthenticated attributes that do not read are left out.
      try {
        const unauth = read(digest.end);
        this.unauthenticated_attributes = attributes(data, unauth, unauth.end);
      } catch (e) {
        if (!(e instanceof DerError)) throw e;
      }
    }
  }

  content_type(): string | null {
    const a = this.get_attribute(OID_CONTENT_TYPE);
    try {
      return a && a.values[0] ? oid(this.data, a.values[0]) : null;
    } catch {
      return null;
    }
  }

  /** The certificate named by the issuer and serial number. */
  cert(): x509 | null {
    return this.certs.find((c) => c.issuer.equals(this.issuer) && c.serial.equals(this.serial_number)) ?? null;
  }

  get_attribute(type: string, unauthenticated = false): Attribute | null {
    const list = unauthenticated ? this.unauthenticated_attributes : this.authenticated_attributes;
    return list.find((a) => a.type === type) ?? null;
  }

  /** The first messageDigest attribute that holds an OCTET STRING; others do not parse as one. */
  message_digest(): Buffer | null {
    const a = this.authenticated_attributes.find((x) => x.type === OID_MESSAGE_DIGEST && x.values[0]?.tag === 0x04);
    return a ? value(this.data, a.values[0]) : null;
  }

  signing_time(): Time | null {
    const a = this.get_attribute(OID_SIGNING_TIME);
    if (!a || !a.values[0]) return null;
    try {
      return readTime(this.data, a.values[0]);
    } catch (e) {
      if (!(e instanceof DerError)) throw e;
      return null;
    }
  }

  counter_signature(): SignerInfo | null {
    const a = this.get_attribute(OID_COUNTER_SIGNATURE, true);
    if (!a || !a.values[0]) return null;
    try {
      return new SignerInfo(this.data, a.values[0], this.certs, a.end);
    } catch (e) {
      if (!(e instanceof DerError)) throw e;
      return null;
    }
  }
}

/** The attributes up to the first malformed one; an unreadable value leaves its attribute empty. */
function attributes(data: Buffer, t: Tlv, limit: number): Attribute[] {
  const out: Attribute[] = [];
  try {
    for (let p = t.body; p < t.end; ) {
      const a = expect(readTlv(data, p, limit), 0x30);
      const type = readTlv(data, a.body, limit);
      const values = expect(readTlv(data, type.end, limit), 0x31);
      // A value set that runs past the attributes leaves its attribute empty;
      // otherwise its values count up to the first one that does not read.
      const items: Tlv[] = [];
      for (let q = values.body; values.end <= t.end && q < values.end; ) {
        let v: Tlv;
        try {
          v = readTlv(data, q);
        } catch (e) {
          if (!(e instanceof DerError)) throw e;
          break;
        }
        if (v.end <= limit) items.push(v);
        q = v.end;
      }
      out.push({ type: oid(data, type), values: items, end: values.end });
      p = values.end;
    }
  } catch (e) {
    if (!(e instanceof DerError)) throw e;
  }
  return out;
}

/** An AlgorithmIdentifier whose parameters are absent or NULL. */
function digestAlgorithm(data: Buffer, t: Tlv): string {
  const [id, params, ...rest] = strictChildren(data, expect(t, 0x30));
  if (rest.length || (params && (params.tag !== 0x05 || params.end !== params.body))) {
    throw new DerError("unexpected digest algorithm parameters");
  }
  return oid(data, id);
}

export class ContentInfo {
  content_type: string | null;
  digest: Buffer;
  digest_algorithm: string | null;
  /** The SpcIndirectDataContent value that the messageDigest attribute covers. */
  raw: Buffer;

  constructor() {
    this.content_type = null;
    this.digest = Buffer.alloc(0);
    this.digest_algorithm = null;
    this.raw = Buffer.alloc(0);
  }

  /**
   * The ContentInfo read within its own length. The SpcAttributeTypeAndOptionalValue
   * length is not used and SpcPeImageData is skipped by its length; the DigestInfo
   * follows it. A content type that is not an OID leaves the content info empty;
   * any other fault fails the whole signature.
   */
  static parse(data: Buffer, t: Tlv): ContentInfo {
    const info = new ContentInfo();
    const end = Math.min(t.end, data.length);
    const read = (at: number) => readTlv(data, at, end);
    const type = read(t.body);
    if (type.tag !== 0x06) return info;
    if (oid(data, type) !== OID_SPC_INDIRECT_DATA) throw new DerError("not SpcIndirectDataContent");
    const wrapper = expect(read(type.end), 0xa0);
    const content = expect(read(wrapper.body), 0x30);
    const attribute = expect(read(content.body), 0x30);
    const kind = read(attribute.body);
    if (oid(data, kind) !== OID_SPC_PE_IMAGE_DATA) throw new DerError("not SpcPeImageData");
    const image = expect(read(kind.end), 0x30);
    const digestInfo = expect(read(image.end), 0x30);
    const algorithm = read(digestInfo.body);
    info.digest_algorithm = DIGESTS[digestAlgorithm(data, algorithm)] ?? null;
    info.digest = value(data, expect(read(algorithm.end), 0x04));
    info.content_type = OID_SPC_INDIRECT_DATA;
    info.raw = value(data, content);
    return info;
  }
}

function hash(data: Uint8Array, algorithm: string): Buffer {
  return createHash(algorithm).update(data).digest();
}

export class PkcsSignature {
  raw: Buffer;
  digest_algorithm: string | null;
  content_info: ContentInfo;
  certificates: x509[];
  signers: SignerInfo[];

  /**
   * The SignedData fields in sequence, the way LIEF's stream reader takes them:
   * a container's length bounds the loop over its elements, and the next field
   * starts where the last element ended, except after the certificates.
   */
  constructor(der: Buffer) {
    this.raw = der;
    const top = expect(readTlv(der, 0), 0x30);
    const type = readTlv(der, top.body);
    if (oid(der, type) !== OID_SIGNED_DATA) throw new DerError("not SignedData");
    const wrapper = expect(readTlv(der, type.end), 0xa0);
    const signed = expect(readTlv(der, wrapper.body), 0x30);
    const version = expect(readTlv(der, signed.body), 0x02);
    if (version.end - version.body !== 1 || der[version.body] !== 1) throw new DerError("SignedData version is not 1");
    const set = expect(readTlv(der, version.end), 0x31);
    const algorithms: Tlv[] = [];
    let p = set.body;
    while (p < set.end) {
      const a = readTlv(der, p);
      algorithms.push(a);
      p = a.end;
    }
    this.digest_algorithm = algorithms.length ? (DIGESTS[digestAlgorithm(der, algorithms[0])] ?? null) : null;
    const content = expect(readTlv(der, p), 0x30);
    this.content_info = ContentInfo.parse(der, content);
    p = content.end;
    // Certificates load in order until the first one that does not parse.
    this.certificates = [];
    const peek = (at: number): Tlv | null => {
      try {
        return readTlv(der, at);
      } catch (e) {
        if (!(e instanceof DerError)) throw e;
        return null;
      }
    };
    let next = peek(p);
    if (next?.tag === 0xa0) {
      for (let q = next.body; q < next.end; ) {
        let c: Tlv;
        try {
          c = readTlv(der, q);
        } catch (e) {
          if (!(e instanceof DerError)) throw e;
          break;
        }
        const cert = x509.parse(der, c);
        if (!cert) break;
        this.certificates.push(cert);
        q = c.end;
      }
      p = next.end;
      next = peek(p);
    }
    if (next?.tag === 0xa1) p = next.end;
    // A signer that does not parse is left out; unreadable signer infos leave none.
    this.signers = [];
    let infos: Tlv;
    try {
      infos = expect(readTlv(der, p), 0x31);
    } catch (e) {
      if (!(e instanceof DerError)) throw e;
      return;
    }
    for (let q = infos.body; q < infos.end; ) {
      let s: Tlv;
      try {
        s = readTlv(der, q, infos.end);
      } catch (e) {
        if (!(e instanceof DerError)) throw e;
        break;
      }
      q = s.end;
      try {
        this.signers.push(new SignerInfo(der, s, this.certificates));
      } catch (e) {
        if (!(e instanceof DerError)) throw e;
      }
    }
  }

  /** The signature checks LIEF's Signature::check makes, without the image digest. */
  check(checks: number = VERIFICATION_CHECKS.DEFAULT): number {
    const F = VERIFICATION_FLAGS;
    if (this.signers.length !== 1) return F.INVALID_SIGNER;
    const signer = this.signers[0];
    const algorithm = signer.digest_algorithm;
    if (this.digest_algorithm === null) return F.UNSUPPORTED_ALGORITHM;
    if (algorithm !== this.digest_algorithm || this.content_info.digest_algorithm !== algorithm) {
      return F.INCONSISTENT_DIGEST_ALGORITHM;
    }
    if (algorithm === null) return F.UNSUPPORTED_ALGORITHM;
    const cert = signer.cert();
    if (!cert) return F.CERT_NOT_FOUND;
    let flags: number = F.OK;
    if (signer.raw_auth_data) {
      if (!cert.check_signature(signer.raw_auth_data, signer.encrypted_digest, algorithm)) return F.BAD_SIGNATURE;
      const expected = signer.message_digest();
      if (!expected) return F.MISSING_PKCS9_MESSAGE_DIGEST;
      if (!hash(this.content_info.raw, algorithm).equals(expected)) return F.BAD_DIGEST;
    } else if (!cert.check_signature(this.content_info.raw, signer.encrypted_digest, algorithm)) {
      return F.BAD_SIGNATURE;
    }
    // A counter-signature that holds stands in for the certificate's lifetime;
    // otherwise the certificate must be valid now.
    const counter = signer.counter_signature();
    const dated = counter !== null && !(checks & VERIFICATION_CHECKS.LIFETIME_SIGNING) && timestamped(signer, counter);
    if (!dated && !(checks & VERIFICATION_CHECKS.SKIP_CERT_TIME)) {
      if (cert.is_too_old()) flags |= F.CERT_EXPIRED;
      if (cert.is_too_young()) flags |= F.CERT_FUTURE;
    }
    return flags;
  }
}

/**
 * The checks LIEF makes of a PKCS #9 counter-signature: its certificate is present,
 * its content type is PKCS #7 data and its message digest is that of the signer's
 * encrypted digest. LIEF reports a failed counter-signer signature but does not act on it.
 */
function timestamped(signer: SignerInfo, counter: SignerInfo): boolean {
  const cert = counter.cert();
  if (!cert || counter.digest_algorithm === null) return false;
  if (counter.content_type() !== OID_PKCS7_DATA) return false;
  const expected = counter.message_digest();
  if (expected === null || !hash(signer.encrypted_digest, counter.digest_algorithm).equals(expected)) return false;
  // The time-stamping certificate must be valid at the time it records.
  const time = counter.signing_time();
  return time === null || (timeCmp(time, cert.valid_from) >= 0 && timeCmp(time, cert.valid_to) <= 0);
}

// ---------------------------------------------------------------------------
// The image

export interface SectionInfo {
  name: string;
  pointerto_raw_data: number;
  sizeof_raw_data: number;
}

export class Binary {
  raw: Buffer;
  optional_header: { checksum: number; sizeof_headers: number };
  sections: SectionInfo[];
  signatures: PkcsSignature[];
  private checksumAt: number;
  private securityAt: number;
  private certificate: { offset: number; size: number };

  constructor(raw: Buffer) {
    this.raw = raw;
    const lfanew = raw.readUInt32LE(0x3c);
    const opt = lfanew + 24;
    const sectionCount = raw.readUInt16LE(lfanew + 6);
    const optSize = raw.readUInt16LE(lfanew + 20);
    const magic = raw.readUInt16LE(opt);
    const plus = magic === 0x20b;
    this.checksumAt = opt + 64;
    this.securityAt = opt + (plus ? 144 : 128);
    this.optional_header = { checksum: raw.readUInt32LE(this.checksumAt), sizeof_headers: raw.readUInt32LE(opt + 60) };
    this.sections = [];
    for (let i = 0; i < sectionCount; i++) {
      const h = opt + optSize + 40 * i;
      const name = raw.subarray(h, h + 8);
      const end = name.indexOf(0);
      this.sections.push({
        name: name.subarray(0, end < 0 ? 8 : end).toString("latin1"),
        sizeof_raw_data: raw.readUInt32LE(h + 16),
        pointerto_raw_data: raw.readUInt32LE(h + 20),
      });
    }
    const offset = raw.readUInt32LE(this.securityAt);
    const size = raw.readUInt32LE(this.securityAt + 4);
    this.certificate = { offset, size };
    this.signatures = [];
    if (offset && size && offset + size <= raw.length) {
      let p = offset;
      while (p + 8 <= offset + size) {
        const length = raw.readUInt32LE(p);
        if (length < 8 || p + length > offset + size) break;
        // LIEF reads the blob whatever the certificate type says.
        try {
          this.signatures.push(new PkcsSignature(Buffer.from(raw.subarray(p + 8, p + length))));
        } catch (e) {
          if (!(e instanceof DerError) && !(e instanceof RangeError) && !(e instanceof TypeError)) throw e;
        }
        p += (length + 7) & ~7;
      }
    }
  }

  get has_signatures(): boolean {
    return this.signatures.length > 0;
  }

  /** The PE checksum over the whole file, with the checksum field as zero. */
  compute_checksum(): number {
    const d = this.raw;
    let sum = 0;
    for (let i = 0; i + 1 < d.length; i += 2) {
      if (i === this.checksumAt || i === this.checksumAt + 2) continue;
      sum += d[i] | (d[i + 1] << 8);
      sum = (sum & 0xffff) + Math.floor(sum / 0x10000);
    }
    if (d.length % 2) {
      sum += d[d.length - 1];
      sum = (sum & 0xffff) + Math.floor(sum / 0x10000);
    }
    sum = (sum & 0xffff) + Math.floor(sum / 0x10000);
    return (sum + d.length) >>> 0;
  }

  /** The Authenticode image digest: headers without the checksum and certificate entry, sections, extra data. */
  authentihash(algorithm: string): Buffer {
    const d = this.raw;
    const h = createHash(algorithm);
    const headers = Math.min(this.optional_header.sizeof_headers, d.length);
    h.update(d.subarray(0, this.checksumAt));
    h.update(d.subarray(this.checksumAt + 4, this.securityAt));
    h.update(d.subarray(this.securityAt + 8, headers));
    const order = this.sections
      .filter((s) => s.sizeof_raw_data)
      .sort((a, b) => a.pointerto_raw_data - b.pointerto_raw_data);
    for (const s of order) {
      h.update(d.subarray(s.pointerto_raw_data, s.pointerto_raw_data + s.sizeof_raw_data));
    }
    // Data after the last section, without the certificate table.
    const end = Math.max(headers, ...order.map((s) => s.pointerto_raw_data + s.sizeof_raw_data));
    const { offset, size } = this.certificate;
    if (end < d.length) {
      if (offset && size && offset >= end && offset + size <= d.length) {
        h.update(d.subarray(end, offset));
        h.update(d.subarray(offset + size));
      } else h.update(d.subarray(end));
    }
    return h.digest();
  }

  get authentihash_md5(): Buffer {
    return this.authentihash("md5");
  }
  get authentihash_sha1(): Buffer {
    return this.authentihash("sha1");
  }
  get authentihash_sha256(): Buffer {
    return this.authentihash("sha256");
  }
  get authentihash_sha512(): Buffer {
    return this.authentihash("sha512");
  }

  /** LIEF's Binary::verify_signature: every signature, then its recorded image digest. */
  verify_signature(checks: number = VERIFICATION_CHECKS.DEFAULT): number {
    if (!this.has_signatures) return VERIFICATION_FLAGS.NO_SIGNATURE;
    for (const sig of this.signatures) {
      if (sig.content_info.content_type !== OID_SPC_INDIRECT_DATA) return VERIFICATION_FLAGS.CORRUPTED_CONTENT_INFO;
      let flags: number = VERIFICATION_FLAGS.OK;
      if (!(checks & VERIFICATION_CHECKS.HASH_ONLY)) flags |= sig.check(checks);
      const digest = sig.digest_algorithm === null ? Buffer.alloc(0) : this.authentihash(sig.digest_algorithm);
      if (!digest.equals(sig.content_info.digest)) flags |= VERIFICATION_FLAGS.BAD_DIGEST;
      if (flags !== VERIFICATION_FLAGS.OK) return flags | VERIFICATION_FLAGS.BAD_SIGNATURE;
    }
    return VERIFICATION_FLAGS.OK;
  }
}

/** lief.PE.parse(raw): null when the data is not a PE image. */
export function parse(raw: Uint8Array): Binary | null {
  const data = Buffer.isBuffer(raw) ? raw : Buffer.from(raw.buffer, raw.byteOffset, raw.length);
  try {
    if (data.length < 0x40 || data.readUInt16LE(0) !== 0x5a4d) return null;
    const lfanew = data.readUInt32LE(0x3c);
    if (lfanew + 24 > data.length || data.readUInt32LE(lfanew) !== 0x4550) return null;
    return new Binary(data);
  } catch (e) {
    if (e instanceof RangeError) return null;
    throw e;
  }
}

export const PE = { parse, Signature };
