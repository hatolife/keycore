"""Optional Chromium regression for the standalone password generator."""
import os
from pathlib import Path

from playwright.sync_api import sync_playwright


def main():
	root = Path(__file__).resolve().parents[1]
	with sync_playwright() as playwright:
		browser = playwright.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM'))
		try:
			page = browser.new_context(offline=True).new_page()
			errors, external = [], []
			page.on('pageerror', lambda error: errors.append(error.name))
			page.on('request', lambda request: external.append(True) if request.url.startswith(('http:', 'https:')) else None)
			page.add_init_script('''window.policyViolations=0;
				document.addEventListener('securitypolicyviolation',()=>window.policyViolations++);''')
			page.goto((root / 'configurator/index.html').as_uri())
			page.locator('a[href="password-generator.html"]').click()
			assert page.url == (root / 'configurator/password-generator.html').as_uri()
			page.bring_to_front()
			assert page.evaluate('isSecureContext && document.hasFocus()')
			result = page.locator('#result')

			def masked(n):
				return result.evaluate('(e,n)=>e.textContent==="•".repeat(n)', n)

			def cleared():
				return page.evaluate('''document.querySelector('#result').textContent==='' &&
					document.querySelector('#reveal').disabled && document.querySelector('#clear').disabled''')

			page.locator('#generate').click()
			assert masked(24)
			page.locator('#reveal').click()
			assert result.evaluate('e=>e.textContent.length===24 && !e.textContent.includes("•")')
			page.locator('#reveal').click()
			assert masked(24)
			page.locator('#length').fill('32')
			assert cleared()
			page.locator('#generate').click()
			assert masked(32)
			page.locator('#reveal').click()
			# Exercise the blur listener without exporting the generated string from the DOM.
			page.evaluate("window.dispatchEvent(new Event('blur'))")
			assert cleared()
			assert page.evaluate('window.policyViolations') == 0
			assert not errors and not external
		finally:
			browser.close()
	print('Password generator file:// Chromium PASS')


if __name__ == '__main__':
	main()
