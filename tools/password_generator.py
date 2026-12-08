"""PC側の明示操作用パスワード生成。保存・転送・ログ出力は行わない。"""
import secrets
import string

CHARACTERS = {
	'lower': string.ascii_lowercase,
	'upper': string.ascii_uppercase,
	'digit': string.digits,
	'symbol': string.punctuation,
}
AMBIGUOUS = frozenset('0O1Il|')
DEFAULT_CLASSES = ('lower', 'upper', 'digit', 'symbol')
MAX_ATTEMPTS = 256


def generate_password(length=24, classes=DEFAULT_CLASSES, exclude_ambiguous=False):
	"""指定した全種類を含む一様な候補を生成する。乱数失敗時は例外を返す。"""
	if type(length) is not int or not 8 <= length <= 256:
		raise ValueError('password length must be 8..256')
	if type(exclude_ambiguous) is not bool:
		raise ValueError('invalid ambiguous character option')
	if not isinstance(classes, (tuple, list)) or not 1 <= len(classes) <= len(CHARACTERS):
		raise ValueError('invalid character classes')
	if any(type(name) is not str or name not in CHARACTERS for name in classes) or len(set(classes)) != len(classes):
		raise ValueError('invalid character classes')
	groups = tuple(''.join(c for c in CHARACTERS[name] if not exclude_ambiguous or c not in AMBIGUOUS) for name in classes)
	alphabet = ''.join(groups)
	# 位置や種類を強制的に埋めず、全候補から条件を満たすものだけを採用する。
	for _ in range(MAX_ATTEMPTS):
		candidate = ''.join(secrets.choice(alphabet) for _ in range(length))
		if all(any(c in group for c in candidate) for group in groups):
			return candidate
	raise RuntimeError('password generation retry limit exceeded')
