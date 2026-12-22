#pragma once

#include <QImage>
#include <QImageReader>
#include <QIODevice>

namespace BoxArtImage
{

// Decodes box art sent by a host. SVG is refused because it can refer to other files.
inline QImage read(QIODevice* device)
{
    QImageReader reader(device);
    if (reader.format().startsWith("svg")) {
        return QImage();
    }

    return reader.read();
}

}
