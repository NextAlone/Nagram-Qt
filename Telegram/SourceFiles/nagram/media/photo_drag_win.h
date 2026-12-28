#pragma once

#include "base/basic_types.h"
#include "base/platform/win/base_windows_shlobj_h.h"

#include <QtCore/QBuffer>
#include <QtCore/QMimeData>
#include <QtGui/QImage>

namespace Nagram::Media {

inline void AddPhotoDragFile(
		QMimeData &mime,
		const QImage &image,
		QByteArray bytes) {
	if (mime.hasUrls()) {
		return;
	}
	const auto jpeg = bytes.startsWith("\xFF\xD8\xFF");
	if (!jpeg) {
		auto buffer = QBuffer(&bytes);
		if (!buffer.open(QIODevice::WriteOnly | QIODevice::Truncate)
			|| !image.save(&buffer, "PNG")) {
			return;
		}
	}

	auto group = FILEGROUPDESCRIPTORW();
	group.cItems = 1;
	auto &file = group.fgd[0];
	file.dwFlags = FD_ATTRIBUTES | FD_FILESIZE;
	file.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
	file.nFileSizeLow = DWORD(bytes.size());
	wcscpy_s(file.cFileName, jpeg ? L"photo.jpg" : L"photo.png");
	mime.setData(
		u"application/x-qt-windows-mime;value=\"FileGroupDescriptorW\""_q,
		QByteArray(reinterpret_cast<const char*>(&group), sizeof(group)));
	mime.setData(
		u"application/x-qt-windows-mime;value=\"FileContents\";index=0"_q,
		std::move(bytes));
}

} // namespace Nagram::Media
