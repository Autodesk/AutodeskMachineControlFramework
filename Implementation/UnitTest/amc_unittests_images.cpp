/*++

Copyright (C) 2022 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
	* Redistributions of source code must retain the above copyright
	  notice, this list of conditions and the following disclaimer.
	* Redistributions in binary form must reproduce the above copyright
	  notice, this list of conditions and the following disclaimer in the
	  documentation and/or other materials provided with the distribution.
	* Neither the name of the Autodesk Inc. nor the
	  names of its contributors may be used to endorse or promote products
	  derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*/

#include "amc_unittests_systemfixture.hpp"
#include "libmcenv_imagedata.hpp"
#include "libmcenv_interfaceexception.hpp"

#include <cmath>

namespace AMCUnitTest {

	class CImageTests : public CBehaviorTests {
		using Format = LibMCEnv::eImagePixelFormat;
		using PNG = LibMCEnv::ePNGStorageFormat;
		using Image = LibMCEnv::Impl::CImageData;
		using Bytes = std::vector<uint8_t>;

		template<class F>
		void expectImageError(LibMCEnvResult code, F action)
		{
			try {
				action();
			}
			catch (ELibMCEnvInterfaceException& error) {
				assertTrue(error.getErrorCode() == code, error.what());
				return;
			}
			assertTrue(false, "Expected image error " + std::to_string(code));
		}

		Bytes encode(Image& image, PNG format)
		{
			std::unique_ptr<LibMCEnv::Impl::IPNGImageStoreOptions> options(image.CreatePNGOptions());
			options->SetStorageFormat(format);
			std::unique_ptr<LibMCEnv::Impl::IPNGImageData> png(image.CreatePNGImage(options.get()));
			uint64_t size = 0;
			png->GetPNGDataStream(0, &size, nullptr);
			assertTrue(size > 8);
			Bytes stream(size);
			png->GetPNGDataStream(size, nullptr, stream.data());
			assertTrue(stream[0] == 137 && stream[1] == 'P' && stream[2] == 'N' && stream[3] == 'G');
			return stream;
		}

		Bytes pixels(Image& image, Format format)
		{
			uint32_t width, height;
			image.GetSizeInPixels(width, height);
			uint64_t size = 0;
			image.GetPixels(0, 0, width, height, format, 0, &size, nullptr);
			Bytes result(size);
			image.GetPixels(0, 0, width, height, format, size, nullptr, result.data());
			return result;
		}

	public:
		std::string getTestGroupName() override { return "ImageData"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("RawInputSize", "Reject truncated RGB and RGBA data before conversion", mandatory, [this]() {
				const Bytes data(8, 42);
				expectImageError(LIBMCENV_ERROR_INVALIDPIXELDATACOUNT, [&]() {
					std::unique_ptr<Image> image(Image::createFromRGB24(data.data(), 5, 2, 1, 96, 96, Format::RGB24bit));
				});
				expectImageError(LIBMCENV_ERROR_INVALIDPIXELDATACOUNT, [&]() {
					std::unique_ptr<Image> image(Image::createFromRGBA32(data.data(), 7, 2, 1, 96, 96, Format::GreyScale8bit));
				});
			});
			registerTest("InclusiveRange", "Legacy rectangle coordinates include the final row and column", mandatory, [this]() {
				for (auto format : {Format::GreyScale8bit, Format::RGB24bit, Format::RGBA32bit}) {
					std::unique_ptr<Image> image(Image::createEmpty(3, 3, 96, 96, format));
					image->Clear(0);
					uint64_t size = 0;
					image->GetPixelRange(1, 1, 2, 2, 0, &size, nullptr);
					assertTrue(size == (format == Format::GreyScale8bit ? 4 : format == Format::RGB24bit ? 12 : 16));
					Bytes data(size);
					for (size_t i = 0; i < size; ++i)
						data[i] = static_cast<uint8_t>(i + 1);
					image->SetPixelRange(1, 1, 2, 2, size, data.data());
					Bytes result(size);
					image->GetPixels(1, 1, 2, 2, format, size, nullptr, result.data());
					assertTrue(result == data && image->GetPixel(0, 1) == 0);
					expectImageError(LIBMCENV_ERROR_INVALIDXCOORDINATERANGE, [&]() {
						image->GetPixelRange(2, 1, 1, 2, size, nullptr, result.data());
					});
				}
			});
			registerTest("PixelOrder", "Red occupies the low byte, with rows stored top to bottom", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(3, 2, 300, 150, Format::RGBA32bit));
				image->Clear(0x44332211);
				image->SetPixel(1, 1, 0x80604020);
				assertTrue(image->GetPixel(0, 0) == 0x44332211);
				assertTrue(image->GetPixel(1, 1) == 0x80604020);
				Bytes row(8);
				image->GetPixels(1, 1, 2, 1, Format::RGBA32bit, row.size(), nullptr, row.data());
				assertTrue(row == Bytes{32, 64, 96, 128, 17, 34, 51, 68});
				image->SetDPI(30, 40);
				double x, y;
				image->GetDPI(x, y);
				assertTrue(x == 30 && y == 40);
				image->GetSizeInMM(x, y);
				assertTrue(std::abs(x - 2.54) < 1e-9 && std::abs(y - 1.27) < 1e-9);
			});
			registerTest("AlphaChannel", "RGBA import preserves transparency and RGB import supplies opaque alpha", mandatory, [this]() {
				const Bytes rgba{3, 6, 9, 0, 20, 40, 60, 127};
				const Bytes rgb{3, 6, 9, 20, 40, 60};
				std::unique_ptr<Image> image(Image::createFromRGBA32(rgba.data(), rgba.size(), 2, 1, 96, 96, Format::RGBA32bit));
				assertTrue(pixels(*image, Format::RGBA32bit) == rgba);
				assertTrue(pixels(*image, Format::RGB24bit) == rgb);
				image->SetPixels(0, 0, 2, 1, Format::RGB24bit, rgb.size(), rgb.data());
				assertTrue(pixels(*image, Format::RGBA32bit) == Bytes{3, 6, 9, 255, 20, 40, 60, 255});
			});
			registerTest("GreyConversion", "RGB and RGBA imports agree with grayscale export", mandatory, [this]() {
				const Bytes rgb{255, 255, 255, 250, 50, 0, 0, 0, 0};
				const Bytes rgba{255, 255, 255, 0, 250, 50, 0, 99, 0, 0, 0, 255};
				const Bytes expected{255, 100, 0};
				std::unique_ptr<Image> image(Image::createFromRGB24(rgb.data(), rgb.size(), 3, 1, 96, 96, Format::RGB24bit));
				assertTrue(pixels(*image, Format::GreyScale8bit) == expected);
				image.reset(Image::createFromRGB24(rgb.data(), rgb.size(), 3, 1, 96, 96, Format::GreyScale8bit));
				assertTrue(pixels(*image, Format::GreyScale8bit) == expected);
				image->SetPixels(0, 0, 3, 1, Format::RGBA32bit, rgba.size(), rgba.data());
				assertTrue(pixels(*image, Format::GreyScale8bit) == expected);
			});
			registerTest("PaddedRows", "Subregion transfers preserve row padding and surrounding pixels", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(4, 3, 96, 96, Format::RGB24bit));
				image->Clear(0);
				Bytes source{1, 2, 3, 4, 5, 6, 17, 18, 7, 8, 9, 10, 11, 12, 19, 20};
				image->ReadFromRawMemory(1, 1, 2, 2, Format::RGB24bit, source.data(), 8);
				assertTrue(image->GetPixel(0, 1) == 0 && image->GetPixel(3, 2) == 0);
				assertTrue(image->GetPixel(1, 1) == 0x030201 && image->GetPixel(2, 2) == 0x0c0b0a);
				Bytes target(16, 99);
				image->WriteToRawMemory(1, 1, 2, 2, Format::RGB24bit, target.data(), 8);
				assertTrue(target == Bytes{1, 2, 3, 4, 5, 6, 99, 99, 7, 8, 9, 10, 11, 12, 99, 99});
			});
			registerTest("PNGColor", "Round trip color and alpha and decode to alternative formats", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(2, 2, 96, 96, Format::RGBA32bit));
				image->Clear(0xff0000ff);
				image->SetPixel(1, 0, 0x8000ff00);
				image->SetPixel(0, 1, 0xffff0000);
				image->SetPixel(1, 1, 0x201e140a);
				auto stream = encode(*image, PNG::RGBA32bit);
				for (auto format : {Format::RGBA32bit, Format::RGB24bit, Format::GreyScale8bit}) {
					std::unique_ptr<Image> decoded(Image::createFromPNG(stream.data(), stream.size(), 96, 96, format));
					assertTrue(decoded->GetPixelFormat() == format);
					assertTrue(pixels(*decoded, format) == pixels(*image, format));
				}
			});
			registerTest("PNGDepths", "Preserve alternating black and white rows across PNG bit depths", mandatory, [this]() {
				const Bytes checker{0, 255, 0, 255, 0, 255, 0, 255, 0, 255, 255, 0, 255, 0, 0};
				for (auto format : {Format::GreyScale8bit, Format::RGB24bit, Format::RGBA32bit}) {
					std::unique_ptr<Image> image(Image::createEmpty(5, 3, 96, 96, format));
					image->SetPixels(0, 0, 5, 3, Format::GreyScale8bit, checker.size(), checker.data());
					for (auto depth : {PNG::BlackWhite1bit, PNG::GreyScale1bit, PNG::GreyScale2bit, PNG::GreyScale4bit,
							PNG::GreyScale8bit, PNG::RGB24bit, PNG::RGBA32bit}) {
						auto stream = encode(*image, depth);
						std::unique_ptr<Image> decoded(Image::createFromPNG(stream.data(), stream.size(), 96, 96, Format::GreyScale8bit));
						assertTrue(pixels(*decoded, Format::GreyScale8bit) == checker,
							"Source " + std::to_string(int(format)) + ", PNG " + std::to_string(int(depth)));
					}
				}
			});
			registerTest("PackedLevels", "Two and four bit grayscale preserve intermediate levels across rows", mandatory, [this]() {
				const Bytes levels{0, 85, 170, 255, 170, 85};
				std::unique_ptr<Image> image(Image::createEmpty(3, 2, 96, 96, Format::GreyScale8bit));
				image->SetPixels(0, 0, 3, 2, Format::GreyScale8bit, levels.size(), levels.data());
				for (auto depth : {PNG::GreyScale2bit, PNG::GreyScale4bit}) {
					auto stream = encode(*image, depth);
					std::unique_ptr<Image> decoded(Image::createFromPNG(stream.data(), stream.size(), 96, 96, Format::GreyScale8bit));
					assertTrue(pixels(*decoded, Format::GreyScale8bit) == levels);
				}
			});
			registerTest("RowConversion", "Convert a cropped RGBA column to grayscale and packed RGB", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(2, 2, 96, 96, Format::RGBA32bit));
				image->Clear(0);
				image->SetPixel(1, 0, 0xff0000ff);
				image->SetPixel(1, 1, 0x80ff0000);
				Bytes grey(2);
				image->GetPixels(1, 0, 1, 2, Format::GreyScale8bit, grey.size(), nullptr, grey.data());
				assertTrue(grey == Bytes{85, 85});
				Bytes packed(4);
				image->GetPixels(1, 0, 1, 2, Format::RGB16bit, packed.size(), nullptr, packed.data());
				assertTrue(packed == Bytes{31, 0, 0, 248});
			});
			registerTest("YUY2", "Neutral chroma produces black and white in alternating order", mandatory, [this]() {
				const Bytes data{16, 128, 235, 128, 235, 128, 16, 128};
				for (auto format : {Format::GreyScale8bit, Format::RGB24bit, Format::RGBA32bit}) {
					std::unique_ptr<Image> image(Image::createFromYUY2(data.data(), data.size(), 2, 2, 96, 96, format));
					assertTrue(pixels(*image, Format::GreyScale8bit) == Bytes{0, 255, 255, 0});
					expectImageError(LIBMCENV_ERROR_INVALIDYUY2BUFFERSIZE, [&]() { image->SetPixelsFromRawYUY2Data(7, data.data()); });
				}
			});
			registerTest("MalformedPNG", "Reject empty, corrupt and truncated streams", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(2, 2, 96, 96, Format::RGB24bit));
				auto stream = encode(*image, PNG::RGB24bit);
				auto decode = [&](size_t size) { std::unique_ptr<Image> result(Image::createFromPNG(stream.data(), size, 96, 96, Format::RGB24bit)); };
				expectImageError(LIBMCENV_ERROR_EMPTYPNGSTREAM, [&]() { decode(0); });
				expectImageError(LIBMCENV_ERROR_COULDNOTLOADPNGIMAGE, [&]() { decode(12); });
				stream[0] = 0;
				expectImageError(LIBMCENV_ERROR_COULDNOTLOADPNGIMAGE, [&]() { decode(stream.size()); });
			});
			registerTest("InvalidRegion", "Reject invalid coordinates and short buffers before modifying pixels", mandatory, [this]() {
				std::unique_ptr<Image> image(Image::createEmpty(2, 2, 96, 96, Format::RGB24bit));
				image->Clear(0x010203);
				Bytes buffer(5, 37);
				expectImageError(LIBMCENV_ERROR_INVALIDXCOORDINATE, [&]() { image->SetPixel(2, 0, 0); });
				expectImageError(LIBMCENV_ERROR_INVALIDYCOORDINATE, [&]() { image->GetPixel(0, 2); });
				expectImageError(LIBMCENV_ERROR_INVALIDPIXELCOUNT, [&]() { image->GetPixels(0, 0, 0, 1, Format::RGB24bit, 0, nullptr, nullptr); });
				expectImageError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { image->GetPixels(0, 0, 2, 1, Format::RGB24bit, 5, nullptr, buffer.data()); });
				expectImageError(LIBMCENV_ERROR_INVALIDPIXELDATACOUNT, [&]() { image->SetPixels(0, 0, 2, 1, Format::RGB24bit, 5, buffer.data()); });
				assertTrue(buffer == Bytes(5, 37) && image->GetPixel(0, 0) == 0x010203);
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerImageTests()
{
	registerTestGroup(std::make_shared<CImageTests>());
}
