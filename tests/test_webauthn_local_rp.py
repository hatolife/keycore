"""Token-free local WebAuthn test RP. Not a production relying party or an unlock method."""
import os
import secrets
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread

from fido2.server import Fido2Server
from fido2.webauthn import (AuthenticatorAttachment, PublicKeyCredentialRpEntity,
                            PublicKeyCredentialUserEntity, UserVerificationRequirement)
from playwright.sync_api import sync_playwright


def run():
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            if self.headers.get('Host') != host or self.path != '/':
                self.send_error(404)
                return
            body = b'<!doctype html><title>KeyCore test RP</title>'
            self.send_response(200)
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Type', 'text/html')
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Content-Security-Policy', "default-src 'none'; frame-ancestors 'none'; base-uri 'none'")
            self.end_headers()
            self.wfile.write(body)

    with HTTPServer(('127.0.0.1', 0), Handler) as httpd, sync_playwright() as pw:
        host = f'localhost:{httpd.server_port}'
        origin = 'http://' + host
        # Localhost is the development secure context. No certificate exceptions,
        # browser security switches, off-machine URLs or stored credentials.
        server = Fido2Server(PublicKeyCredentialRpEntity(id='localhost', name='KeyCore test RP'),
                            verify_origin=lambda value: value == origin)
        user = PublicKeyCredentialUserEntity(id=secrets.token_bytes(32), name='fixture', display_name='fixture')
        worker = Thread(target=httpd.serve_forever, daemon=True)
        worker.start()
        try:
            browser = pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'))
            try:
                context = browser.new_context()
                page = context.new_page()
                page.goto(origin + '/')
                assert page.evaluate('location.origin') == origin and page.evaluate('isSecureContext')
                cdp = context.new_cdp_session(page)
                cdp.send('WebAuthn.enable')
                authenticator = cdp.send('WebAuthn.addVirtualAuthenticator', {'options': {
                    'protocol': 'ctap2', 'transport': 'usb', 'hasResidentKey': True,
                    'hasUserVerification': True, 'isUserVerified': True, 'automaticPresenceSimulation': True}})
                try:
                    verification = UserVerificationRequirement.REQUIRED
                    create, state = server.register_begin(user, user_verification=verification,
                                                          authenticator_attachment=AuthenticatorAttachment.CROSS_PLATFORM)
                    result = page.evaluate('''async options=>{
                        const publicKey=PublicKeyCredential.parseCreationOptionsFromJSON(options);
                        return (await navigator.credentials.create({publicKey,signal:AbortSignal.timeout(10000)})).toJSON();
                    }''', dict(create)['publicKey'])
                    registered = server.register_complete(state, result)
                    assert registered.is_user_present() and registered.is_user_verified()
                    credentials = [registered.credential_data]
                    request, state = server.authenticate_begin(credentials, user_verification=verification)
                    assertion = page.evaluate('''async options=>{
                        const publicKey=PublicKeyCredential.parseRequestOptionsFromJSON(options);
                        return (await navigator.credentials.get({publicKey,signal:AbortSignal.timeout(10000)})).toJSON();
                    }''', dict(request)['publicKey'])
                    assert server.authenticate_complete(state, credentials, assertion) == credentials[0]
                    assert create.public_key.challenge != request.public_key.challenge
                    print('Chromium localhost WebAuthn registration / independent UV assertion PASS (virtual CTAP2 USB)')
                finally:
                    cdp.send('WebAuthn.removeVirtualAuthenticator', authenticator)
                    cdp.send('WebAuthn.disable')
                    context.close()
            finally:
                browser.close()
        finally:
            httpd.shutdown()
            worker.join(timeout=5)


if __name__ == '__main__':
    run()
