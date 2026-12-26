import os
import unittest
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PyQt5.QtCore import QBuffer, QIODevice, QThread, pyqtSignal
from PyQt5.QtGui import QImage, QColor
from PyQt5.QtWidgets import QApplication
from main import WindowClass, is_youtube_url


class FakePreview(QThread):
    image_ready = pyqtSignal(str, bytes, str)
    failed = pyqtSignal(str)

    def __init__(self, url, parent=None):
        super().__init__(parent)
        self.url = url

    def run(self):
        image = QImage(8, 8, QImage.Format_RGB32)
        image.fill(QColor("green"))
        buffer = QBuffer()
        buffer.open(QIODevice.WriteOnly)
        image.save(buffer, "PNG")
        self.image_ready.emit(self.url, bytes(buffer.data()), "YouTube video frame")


class YouTubePreviewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def test_url_validation(self):
        self.assertTrue(is_youtube_url("https://www.youtube.com/watch?v=abc"))
        self.assertTrue(is_youtube_url("https://youtu.be/abc"))
        self.assertTrue(is_youtube_url("https://www.youtube.com/shorts/abc"))
        self.assertFalse(is_youtube_url("https://youtube.com/watch"))
        self.assertFalse(is_youtube_url("https://youtube.com.example.org/watch?v=abc"))

    def test_preview_and_cache(self):
        window = WindowClass()
        with patch("main.YouTubePreviewWorker", FakePreview):
            window.line_link.setText("https://youtu.be/abc")
            self.assertEqual(window.current_youtube_url(), "https://youtu.be/abc")
            window.preview_timer.stop()
            window.start_youtube_preview()
            window.preview_worker.wait()
            for _ in range(5):
                self.app.processEvents()
            self.assertIn("https://youtu.be/abc", window.preview_cache)
            self.assertFalse(window.source_preview.pixmap().isNull())
            window.queue_youtube_preview()
            self.assertFalse(window.preview_timer.isActive())
        window.close()


if __name__ == "__main__":
    unittest.main()
