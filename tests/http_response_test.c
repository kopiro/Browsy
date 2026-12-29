#include <stdio.h>
#include <string.h>
#include "../src/http_response.h"

static const char kHelloResponse[] =
	"HTTP/1.1 200 OK\r\n"
	"Accept-Ranges: bytes\r\n"
	"Content-Length: 287\r\n"
	"Content-Type: text/html\r\n"
	"Date: Fri, 20 Mar 2026 17:05:09 GMT\r\n"
	"Etag: \"69b6cead-11f\"\r\n"
	"Last-Modified: Sun, 15 Mar 2026 15:22:21 GMT\r\n"
	"Server: nginx\r\n"
	"\r\n"
	"<!DOCTYPE html>\n"
	"<html lang=\"en\">\n"
	"<head>\n"
	"  <meta charset=\"utf-8\">\n"
	"  <title>Hello Kopiro</title>\n"
	"  <style>\n"
	"    body {\n"
	"      margin: 24px;\n"
	"      background: #fff;\n"
	"      color: #000;\n"
	"      font-family: serif;\n"
	"    }\n"
	"  </style>\n"
	"</head>\n"
	"<body>\n"
	"  <p>HELLO FROM <b>KOPIRO</b></p>\n"
	"</body>\n"
	"</html>\n";

static int Check(int condition, const char *message)
{
	if (!condition) {
		fprintf(stderr, "FAIL: %s\n", message);
		return 1;
	}
	return 0;
}

static int CheckReadBoundaries(void)
{
	const long total = (long)strlen(kHelloResponse);
	const long expectedHeader = (long)(strstr(kHelloResponse, "\r\n\r\n") -
			kHelloResponse) + 4;
	char received[sizeof kHelloResponse];
	long split;

	for (split = 0; split <= total; split++) {
		long headerEnd;
		long length = -1;
		long bodyRead = 0;
		long offset = 0;
		int part;

		/* Fill the unread portion with bytes that cannot terminate a line. */
		memset(received, '?', sizeof received);
		for (part = 0; part < 2; part++) {
			long available = part ? total : split;
			memcpy(received + offset, kHelloResponse + offset,
					(size_t)(available - offset));
			headerEnd = HTTPFindHeaderEnd(received, available);
			if (headerEnd != (available < expectedHeader ? -1 : expectedHeader)) {
				fprintf(stderr, "FAIL: header ends at %ld with %ld bytes (want %ld)\n",
						headerEnd, available, expectedHeader);
				return 1;
			}
			if (Check(HTTPLooksLikeResponse(received, available) == (available >= 5),
					"only a complete response signature should match")) return 1;
			if (headerEnd >= 0) {
				long begin = offset < headerEnd ? headerEnd : offset;
				if (Check(HTTPParseStatusCode(received, headerEnd) == 200,
						"status should survive fragmented reads")) return 1;
				length = HTTPParseContentLength(received, headerEnd);
				if (Check(length == 287, "length should survive fragmented reads")) return 1;
				bodyRead += HTTPClipBodyBytes(length, bodyRead,
						(unsigned short)(available - begin));
			}
			if (Check(bodyRead == (available > expectedHeader ? available - expectedHeader : 0),
					"all and only body bytes should be consumed")) return 1;
			if (Check(HTTPResponseComplete(headerEnd >= 0, length, bodyRead, false) ==
					(available == total), "premature response completion")) return 1;
			if (Check(HTTPResponseComplete(headerEnd >= 0, length, bodyRead, true) ==
					(available == total), "early EOF should not complete a response")) return 1;
			offset = available;
		}
		if (Check(bodyRead == length &&
				memcmp(received + headerEnd, kHelloResponse + expectedHeader,
					(size_t)length) == 0, "body changed at a read boundary")) return 1;
	}
	return 0;
}

int main(void)
{
	long responseLen = (long)strlen(kHelloResponse);
	long headerEnd = HTTPFindHeaderEnd(kHelloResponse, responseLen);
	long contentLength;
	const char *body;
	long bodyLen;

	if (Check(HTTPLooksLikeResponse(kHelloResponse, responseLen),
			"response signature should be detected")) return 1;
	if (Check(headerEnd > 0, "header terminator should be found")) return 1;
	if (Check(HTTPParseStatusCode(kHelloResponse, headerEnd) == 200,
			"status code should parse as 200")) return 1;

	contentLength = HTTPParseContentLength(kHelloResponse, headerEnd);
	if (Check(contentLength == 287, "content length should parse as 287")) {
		return 1;
	}

	body = kHelloResponse + headerEnd;
	bodyLen = responseLen - headerEnd;
	if (Check(bodyLen == contentLength,
			"body length should match parsed content length")) return 1;
	if (Check(strncmp(body, "<!DOCTYPE html>", 15) == 0,
			"body should begin at the HTML payload")) return 1;
	if (Check(HTTPClipBodyBytes(contentLength, 0, 1024) == 287,
			"initial body clip should cap to content length")) return 1;
	if (Check(HTTPClipBodyBytes(contentLength, contentLength, 1024) == 0,
			"no bytes should remain after the full body is read")) return 1;

	if (Check(HTTPFindHeaderEnd("x\n\n", 3) == 3 &&
			HTTPFindHeaderEnd("x\r\r", 3) == 3, "single-byte newlines should work")) return 1;
	if (Check(!HTTPResponseComplete(true, -1, 5, false) &&
			HTTPResponseComplete(true, -1, 5, true), "close-delimited body")) return 1;
	if (Check(HTTPResponseComplete(true, 0, 0, false), "empty body")) return 1;
	if (CheckReadBoundaries()) return 1;
	puts("http_response_test: ok");
	return 0;
}
