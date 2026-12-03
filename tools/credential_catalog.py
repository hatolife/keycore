"""標準CTAP CredentialManagementの読み取り専用カタログ。"""
from dataclasses import dataclass, field
from hashlib import sha256
from enum import IntEnum


class Result(IntEnum):
	EXISTING_CRED_COUNT = 1
	MAX_REMAINING_COUNT = 2
	RP = 3
	RP_ID_HASH = 4
	USER = 6
	CREDENTIAL_ID = 7


MAX_CREDENTIALS = 1024


class CatalogError(ValueError):
	pass


def _count(value):
	if type(value) is not int or not 0 <= value <= 0xffffffff:
		raise CatalogError('invalid credential count')
	return value


def _text(value, limit, required=False):
	if not isinstance(value, str) or len(value) > limit or (required and not value.strip()) or any(ord(c) < 32 or 0xd800 <= ord(c) <= 0xdfff for c in value):
		raise CatalogError('invalid credential text')
	return value


def _bytes(value, maximum):
	if not isinstance(value, bytes) or not 1 <= len(value) <= maximum:
		raise CatalogError('invalid credential identifier')
	return value


@dataclass(frozen=True, repr=False)
class Credential:
	rp_id: str
	service: str
	account: str
	display_name: str
	user_id: bytes = field(repr=False)
	credential_id: bytes = field(repr=False)

	def display(self):
		# 識別子や公開鍵を表示・台帳へ暗黙に複製しない。
		return dict(rp_id=self.rp_id, service=self.service, account=self.account, display_name=self.display_name)


@dataclass(frozen=True, repr=False)
class Catalog:
	existing: int
	remaining: int
	credentials: tuple = field(repr=False)

	def display(self):
		return [item.display() for item in self.credentials]


def _metadata(manager):
	metadata = manager.get_metadata()
	return _count(metadata[Result.EXISTING_CRED_COUNT]), _count(metadata[Result.MAX_REMAINING_COUNT])


def read_catalog(manager):
	# PIN/UVとcm権限を取得済みの内部CredentialManagementを受け取る。
	# 列挙途中の失敗や件数不一致で部分結果を公開しない。
	try:
		existing, remaining = _metadata(manager)
		if existing > MAX_CREDENTIALS:
			raise CatalogError('credential limit exceeded')
		items, seen_rps, seen_ids = [], set(), set()
		if existing:
			for entry in manager.enumerate_rps():
				rp = entry[Result.RP]
				rp_id = _text(rp['id'], 253, True)
				service = _text(rp.get('name', ''), 256)
				rp_hash = entry[Result.RP_ID_HASH]
				if not isinstance(rp_hash, bytes) or rp_hash != sha256(rp_id.encode('utf-8')).digest() or rp_hash in seen_rps or len(seen_rps) >= existing:
					raise CatalogError('invalid or duplicate RP')
				seen_rps.add(rp_hash)
				before = len(items)
				for entry in manager.enumerate_creds(rp_hash):
					user, descriptor = entry[Result.USER], entry[Result.CREDENTIAL_ID]
					ident = _bytes(descriptor['id'], 4096)
					if descriptor['type'] != 'public-key' or ident in seen_ids or len(items) >= existing:
						raise CatalogError('invalid or duplicate credential')
					seen_ids.add(ident)
					items.append(Credential(rp_id, service, _text(user.get('name', ''), 256), _text(user.get('displayName', ''), 256), _bytes(user['id'], 64), ident))
				if len(items) == before:
					raise CatalogError('empty RP enumeration')
		if len(items) != existing or _metadata(manager) != (existing, remaining):
			raise CatalogError('credential enumeration changed')
		return Catalog(existing, remaining, tuple(items))
	except CatalogError:
		raise
	except (KeyError, TypeError, AttributeError, UnicodeError):
		raise CatalogError('invalid credential management response') from None
