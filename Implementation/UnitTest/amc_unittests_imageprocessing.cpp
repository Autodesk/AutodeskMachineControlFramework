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

#include "amc_unittests_environmentfixture.hpp"

#include "libmcenv_imagedata.hpp"
#include <cmath>
#include <limits>

namespace AMCUnitTest {
	namespace {
		using Format = LibMCEnv::eImagePixelFormat;
		using PNG = LibMCEnv::ePNGStorageFormat;
		using Image = LibMCEnv::Impl::CImageData;
		constexpr auto grey = Format::GreyScale8bit;
		constexpr auto packed = Format::RGB16bit;
		constexpr auto rgb = Format::RGB24bit;
		constexpr auto rgba = Format::RGBA32bit;
		constexpr auto invalidFormat = static_cast<Format>(999);

		auto canvas(Format format, uint32_t width = 3, uint32_t height = 2)
		{
			return own(Image::createEmpty(width, height, 96, 96, format));
		}

		Bytes pixels(Image& image, Format format)
		{
			uint32_t width = 0, height = 0;
			image.GetSizeInPixels(width, height);
			uint64_t size = 0;
			image.GetPixels(0, 0, width, height, format, 0, &size, nullptr);
			Bytes data(size);
			image.GetPixels(0, 0, width, height, format, size, nullptr, data.data());
			return data;
		}

		// Primary colors are exactly representable in all three color formats.
		// Use independent byte sequences so inverse conversion bugs cannot cancel.
		const Bytes colors24{248,0,0, 0,252,0, 0,0,248, 120,120,120};
		const Bytes colors32{248,0,0,255, 0,252,0,255, 0,0,248,255, 120,120,120,255};
		const Bytes colors16{31,0, 224,7, 0,248, 207,123};
		const Bytes averages{82,84,82,120};
		const Bytes levels{0,8,128,248};
		const Bytes levels16{0,0, 65,8, 16,132, 223,255};
		const Bytes levels24{0,0,0, 8,8,8, 128,128,128, 248,248,248};
		const Bytes levels32{0,0,0,255, 8,8,8,255, 128,128,128,255, 248,248,248,255};

		bool converts(Format source, Format target, const Bytes& input, const Bytes& expected)
		{
			auto original = canvas(source, 2, 2);
			original->SetPixels(0, 0, 2, 2, source, input.size(), input.data());
			if (pixels(*original, target) != expected)
				return false;

			auto converted = canvas(target, 2, 2);
			converted->SetPixels(0, 0, 2, 2, source, input.size(), input.data());
			return pixels(*converted, target) == expected;
		}

		Bytes pngBytes(LibMCEnv::Impl::IPNGImageData* png)
		{
			uint64_t size = 0;
			png->GetPNGDataStream(0, &size, nullptr);
			Bytes data(size);
			png->GetPNGDataStream(size, nullptr, data.data());
			return data;
		}

		Bytes jpegBytes(LibMCEnv::Impl::IJPEGImageData* jpeg)
		{
			uint64_t size = 0;
			jpeg->GetJPEGDataStream(0, &size, nullptr);
			Bytes data(size);
			jpeg->GetJPEGDataStream(size, nullptr, data.data());
			return data;
		}

		Bytes readEncoded(LibMCEnv::Impl::ITempStreamWriter* writer)
		{
			auto reader = own(writer->GetStreamReader());
			Bytes data(reader->GetSize());
			reader->ReadAllData(data.size(), nullptr, data.data());
			return data;
		}
	}

	class CImagePixelsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ImagePixels"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("GreyToGrey", "Check Grey to Grey on import and export", mandatory, [this]() {
				assertTrue(converts(grey, grey, levels, levels));
			});
			registerTest("GreyToRGB16", "Check Grey to RGB16 on import and export", mandatory, [this]() {
				assertTrue(converts(grey, packed, levels, levels16));
			});
			registerTest("GreyToRGB24", "Check Grey to RGB24 on import and export", mandatory, [this]() {
				assertTrue(converts(grey, rgb, levels, levels24));
			});
			registerTest("GreyToRGBA", "Check Grey to RGBA on import and export", mandatory, [this]() {
				assertTrue(converts(grey, rgba, levels, levels32));
			});
			registerTest("RGB16ToGrey", "Check RGB16 to Grey on import and export", mandatory, [this]() {
				assertTrue(converts(packed, grey, colors16, averages));
			});
			registerTest("RGB16ToRGB16", "Check RGB16 to RGB16 on import and export", mandatory, [this]() {
				assertTrue(converts(packed, packed, colors16, colors16));
			});
			registerTest("RGB16ToRGB24", "Check RGB16 to RGB24 on import and export", mandatory, [this]() {
				assertTrue(converts(packed, rgb, colors16, colors24));
			});
			registerTest("RGB16ToRGBA", "Check RGB16 to RGBA on import and export", mandatory, [this]() {
				assertTrue(converts(packed, rgba, colors16, colors32));
			});
			registerTest("RGB24ToGrey", "Check RGB24 to Grey on import and export", mandatory, [this]() {
				assertTrue(converts(rgb, grey, colors24, averages));
			});
			registerTest("RGB24ToRGB16", "Check RGB24 to RGB16 on import and export", mandatory, [this]() {
				assertTrue(converts(rgb, packed, colors24, colors16));
			});
			registerTest("RGB24ToRGB24", "Check RGB24 to RGB24 on import and export", mandatory, [this]() {
				assertTrue(converts(rgb, rgb, colors24, colors24));
			});
			registerTest("RGB24ToRGBA", "Check RGB24 to RGBA on import and export", mandatory, [this]() {
				assertTrue(converts(rgb, rgba, colors24, colors32));
			});
			registerTest("RGBAToGrey", "Check RGBA to Grey on import and export", mandatory, [this]() {
				assertTrue(converts(rgba, grey, colors32, averages));
			});
			registerTest("RGBAToRGB16", "Check RGBA to RGB16 on import and export", mandatory, [this]() {
				assertTrue(converts(rgba, packed, colors32, colors16));
			});
			registerTest("RGBAToRGB24", "Check RGBA to RGB24 on import and export", mandatory, [this]() {
				assertTrue(converts(rgba, rgb, colors32, colors24));
			});
			registerTest("RGBAToRGBA", "Check RGBA to RGBA on import and export", mandatory, [this]() {
				assertTrue(converts(rgba, rgba, colors32, colors32));
			});
			registerTest("PhysicalSize", "Calculate dimensions independently for each axis", mandatory, [this]() {
				auto image = canvas(rgba);
				image->SetDPI(30, 40);
				double x = 0, y = 0;
				image->GetSizeInMM(x, y);
				assertTrue(std::abs(x - 2.54) < 1e-8 && std::abs(y - 1.27) < 1e-8);
			});
			registerTest("DPIValidation", "Reject zero negative and nonfinite DPI without a partial update", mandatory, [this]() {
				auto image = canvas(rgba);
				expectSDKError(LIBMCENV_ERROR_INVALIDDPIVALUE, [&]() { image->SetDPI(120, 0); });
				expectSDKError(LIBMCENV_ERROR_INVALIDDPIVALUE, [&]() { image->SetDPI(-1, 120); });
				expectSDKError(LIBMCENV_ERROR_INVALIDDPIVALUE, [&]() { image->SetDPI(std::numeric_limits<double>::quiet_NaN(), 10); });
				double x = 0, y = 0;
				image->GetDPI(x, y);
				assertTrue(x == 96 && y == 96);
			});
			registerTest("InvalidCreation", "Reject empty dimensions and invalid calibration", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELCOUNT, [&]() { canvas(rgb, 0, 2); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELCOUNT, [&]() { canvas(grey, 1, 0); });
				expectSDKError(LIBMCENV_ERROR_INVALIDDPIVALUE, [&]() { own(Image::createEmpty(1, 1, 72, -1, rgb)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELFORMAT, [&]() { canvas(invalidFormat); });
			});
			registerTest("PackedPixel", "Address individual little endian RGB565 pixels", mandatory, [this]() {
				auto image = canvas(packed);
				assertTrue(image->GetPixel(0, 0) == 65535);
				image->Clear(0x1234);
				image->SetPixel(2, 1, 0xabcd);
				assertTrue(image->GetPixel(1, 1) == 0x1234 && image->GetPixel(2, 1) == 0xabcd);
				assertTrue(pixels(*image, packed) == Bytes{52,18, 52,18, 52,18, 52,18, 52,18, 205,171});
			});
			registerTest("PackedRange", "Use two bytes per pixel for inclusive packed ranges", mandatory, [this]() {
				auto image = canvas(packed);
				image->SetPixelRange(1, 0, 2, 1, colors16.size(), colors16.data());
				Bytes data(8);
				image->GetPixelRange(1, 0, 2, 1, data.size(), nullptr, data.data());
				assertTrue(data == colors16 && image->GetPixel(0, 1) == 65535);
			});
			registerTest("PackedStride", "Honor odd byte strides and unaligned addresses in both directions", mandatory, [this]() {
				auto image = canvas(rgba);
				Bytes input{1,31,0, 2,224,7};
				image->ReadFromRawMemory(1, 0, 1, 2, packed, input.data() + 1, 3);
				assertTrue(image->GetPixel(1, 0) == 0xff0000f8 && image->GetPixel(1, 1) == 0xff00fc00);
				Bytes output(7, 88);
				image->WriteToRawMemory(1, 0, 1, 2, packed, output.data() + 1, 3);
				assertTrue(output == Bytes{88,31,0,88,224,7,88});
			});
			registerTest("PaddedGrey", "Read a cropped grayscale region into packed pixels without touching neighbors", mandatory, [this]() {
				auto image = canvas(packed);
				Bytes data{8,128,9, 0,248,9};
				image->ReadFromRawMemory(1, 0, 2, 2, grey, data.data(), 3);
				assertTrue(pixels(*image, packed) == Bytes{255,255,65,8,16,132, 255,255,0,0,223,255});
			});
			registerTest("ConvertInPlace", "Change formats in place while preserving calibration and dimensions", mandatory, [this]() {
				auto image = own(Image::createFromRGB24(colors24.data(), 12, 2, 2, 100, 200, rgb));
				image->ChangePixelFormat(packed);
				assertTrue(image->GetPixelFormat() == packed && pixels(*image, packed) == colors16);
				image->ChangePixelFormat(rgba);
				assertTrue(pixels(*image, rgba) == colors32);
				image->ChangePixelFormat(grey);
				assertTrue(pixels(*image, grey) == averages);
				double x = 0, y = 0;
				image->GetDPI(x, y);
				assertTrue(x == 100 && y == 200);
			});
			registerTest("FailedConversion", "Leave format and pixels intact on unsupported conversion", mandatory, [this]() {
				auto image = canvas(rgba);
				image->Clear(0x10203040);
				image->ChangePixelFormat(rgba);
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELFORMAT, [&]() { image->ChangePixelFormat(invalidFormat); });
				assertTrue(image->GetPixelFormat() == rgba && image->GetPixel(2, 1) == 0x10203040);
			});
			registerTest("NullInputs", "Reject absent raw input and output buffers", mandatory, [this]() {
				auto image = canvas(rgba);
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { image->SetPixels(0, 0, 1, 1, rgb, 3, nullptr); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { image->ReadFromRawMemory(0, 0, 1, 1, rgb, nullptr, 3); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { image->WriteToRawMemory(0, 0, 1, 1, rgb, nullptr, 3); });
			});
			registerTest("InvalidFormats", "Reject unsupported conversion requests before writing", mandatory, [this]() {
				auto image = canvas(rgba);
				Bytes data(4, 4);
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELFORMAT, [&]() { image->SetPixels(0, 0, 1, 1, invalidFormat, 4, data.data()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELFORMAT, [&]() { image->GetPixels(0, 0, 1, 1, invalidFormat, 4, nullptr, data.data()); });
				assertTrue(data == Bytes(4, 4));
			});
			registerTest("OversizedRegion", "Reject extent overflow and empty dimensions", mandatory, [this]() {
				auto image = canvas(rgba);
				expectSDKError(LIBMCENV_ERROR_INVALIDXCOORDINATE, [&]() { image->GetPixels(1, 0, 0xffffffffu, 1, grey, 0, nullptr, nullptr); });
				expectSDKError(LIBMCENV_ERROR_INVALIDYCOORDINATE, [&]() { image->SetPixels(0, 1, 1, 0xffffffffu, grey, 4, levels.data()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPIXELCOUNT, [&]() { image->GetPixels(0, 0, 0, 1, grey, 0, nullptr, nullptr); });
			});
			registerTest("GreyLimits", "Reject invalid gray fill values without clearing the image", mandatory, [this]() {
				auto image = canvas(grey);
				expectSDKError(LIBMCENV_ERROR_INVALIDDEFAULTIMAGEVALUE, [&]() { image->Clear(256); });
				assertTrue(image->GetPixel(2, 1) == 128);
			});
			registerTest("YUY2Packed", "Advance one packed pixel for every luminance sample", mandatory, [this]() {
				Bytes yuv{16,128,235,128, 235,128,16,128};
				auto image = own(Image::createFromYUY2(yuv.data(), 8, 2, 2, 96, 96, packed));
				assertTrue(pixels(*image, packed) == Bytes{0,0, 255,255, 255,255, 0,0});
			});
			registerTest("YUY2Grey", "Clamp out of range YUY2 luminance", mandatory, [this]() {
				Bytes yuv{0,128,255,128, 16,128,235,128};
				auto image = canvas(grey, 2, 2);
				image->SetPixelsFromRawYUY2Data(8, yuv.data());
				assertTrue(pixels(*image, grey) == Bytes{0,255,0,255});
			});
			registerTest("YUY2Errors", "Reject odd dimensions and incomplete or absent samples", mandatory, [this]() {
				Bytes yuv{16,128,235,128, 235,128,16,128};
				expectSDKError(LIBMCENV_ERROR_YUY2PIXELCOUNTMUSTBEAMULTIPLEOF2, [&]() { canvas(rgb)->SetPixelsFromRawYUY2Data(8, yuv.data()); });
				auto image = canvas(rgb, 2, 2);
				expectSDKError(LIBMCENV_ERROR_INVALIDYUY2BUFFERSIZE, [&]() { image->SetPixelsFromRawYUY2Data(7, yuv.data()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { image->SetPixelsFromRawYUY2Data(8, nullptr); });
			});
		}
	};

	class CImageCodecsTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ImageCodecs"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("PNGOptions", "Reset PNG storage settings to RGB", mandatory, [this]() {
				auto image = canvas(rgba);
				auto options = own(image->CreatePNGOptions());
				assertTrue(options->GetStorageFormat() == PNG::RGB24bit);
				options->SetStorageFormat(PNG::RGBA32bit);
				assertTrue(options->GetStorageFormat() == PNG::RGBA32bit);
				options->ResetToDefaults();
				assertTrue(options->GetStorageFormat() == PNG::RGB24bit);
			});
			registerTest("PNGInvalidFormat", "Reject unsupported PNG export formats", mandatory, [this]() {
				auto image = canvas(rgba);
				auto options = own(image->CreatePNGOptions());
				options->SetStorageFormat(PNG::Unknown);
				expectSDKError(LIBMCENV_ERROR_INVALIDPNGEXPORTFORMAT, [&]() { own(image->CreatePNGImage(options.get())); });
			});
			registerTest("PNGDimensions", "Report the encoded pixel dimensions", mandatory, [this]() {
				auto image = canvas(rgba);
				auto png = own(image->CreatePNGImage(nullptr));
				uint32_t x = 0, y = 0;
				png->GetSizeInPixels(x, y);
				assertTrue(x == 3 && y == 2);
			});
			registerTest("PNGShortBuffer", "Validate PNG output capacity and destination", mandatory, [this]() {
				auto image = canvas(rgba);
				auto png = own(image->CreatePNGImage(nullptr));
				Bytes data(2, 77);
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { png->GetPNGDataStream(2, nullptr, data.data()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { png->WriteToStream(nullptr); });
				assertTrue(data == Bytes(2, 77));
			});
			registerTest("PNGStream", "Write the exact PNG data to a temporary stream", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				auto image = canvas(rgba);
				auto png = own(image->CreatePNGImage(nullptr));
				png->WriteToStream(writer.get());
				assertTrue(readEncoded(writer.get()) == pngBytes(png.get()));
			});
			registerTest("PNGPackedDecode", "Decode RGB colors to packed pixels", mandatory, [this]() {
				auto image = own(Image::createFromRGB24(colors24.data(), 12, 2, 2, 96, 96, rgb));
				auto data = pngBytes(own(image->CreatePNGImage(nullptr)).get());
				auto decoded = own(Image::createFromPNG(data.data(), data.size(), 96, 96, packed));
				assertTrue(pixels(*decoded, packed) == colors16);
			});
			registerTest("PNGPackedEncode", "Export a packed image with opaque alpha", mandatory, [this]() {
				auto image = own(Image::createFromRGBA32(colors32.data(), 16, 2, 2, 96, 96, packed));
				auto options = own(image->CreatePNGOptions());
				options->SetStorageFormat(PNG::RGBA32bit);
				auto data = pngBytes(own(image->CreatePNGImage(options.get())).get());
				auto decoded = own(Image::createFromPNG(data.data(), data.size(), 96, 96, rgba));
				assertTrue(pixels(*decoded, rgba) == colors32);
			});
			registerTest("PNGPackedThreshold", "Pack monochrome pixels across a partial row byte", mandatory, [this]() {
				auto image = canvas(packed);
				image->Clear(0);
				image->SetPixel(2, 0, 65535);
				image->SetPixel(0, 1, 65535);
				auto options = own(image->CreatePNGOptions());
				options->SetStorageFormat(PNG::BlackWhite1bit);
				auto data = pngBytes(own(image->CreatePNGImage(options.get())).get());
				auto decoded = own(Image::createFromPNG(data.data(), data.size(), 96, 96, grey));
				assertTrue(pixels(*decoded, grey) == Bytes{0,0,255,255,0,0});
			});
			registerTest("JPEGDimensions", "Verify JPEG dimensions after resetting storage options", mandatory, [this]() {
				auto image = canvas(rgb, 16, 8);
				auto options = own(image->CreateJPEGOptions());
				options->ResetToDefaults();
				auto jpeg = own(image->CreateJPEGImage(options.get()));
				uint32_t x = 0, y = 0;
				jpeg->GetSizeInPixels(x, y);
				assertTrue(x == 16 && y == 8);
			});
			registerTest("JPEGShortBuffer", "Reject short JPEG buffers and absent destinations", mandatory, [this]() {
				auto image = canvas(rgba, 8, 8);
				image->Clear(0x802060c0);
				auto jpeg = own(image->CreateJPEGImage(nullptr));
				Bytes data(1, 9);
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { jpeg->GetJPEGDataStream(1, nullptr, data.data()); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { jpeg->WriteToStream(nullptr); });
				assertTrue(data[0] == 9);
			});
			registerTest("JPEGStream", "Verify JPEG stream content and end markers", mandatory, [this]() {
				CEnvironmentFixture f;
				auto writer = own(f.state.CreateTemporaryStream("data.bin", "application/octet-stream"));
				auto image = canvas(rgba, 8, 8);
				image->Clear(0x802060c0);
				auto jpeg = own(image->CreateJPEGImage(nullptr));
				jpeg->WriteToStream(writer.get());
				auto bytes = readEncoded(writer.get());
				assertTrue(bytes == jpegBytes(jpeg.get()) && bytes.size() > 4);
				assertTrue(bytes[0] == 255 && bytes[1] == 216 && bytes[bytes.size() - 2] == 255 && bytes.back() == 217);
			});
			registerTest("JPEGColor", "Decode uniform color without reversing red and blue", mandatory, [this]() {
				auto image = canvas(rgba, 8, 8);
				image->Clear(0x802060c0);
				auto jpeg = own(image->CreateJPEGImage(nullptr));
				auto data = jpegBytes(jpeg.get());
				auto decoded = own(Image::createFromJPEG(data.data(), data.size(), 96, 96, rgba));
				auto color = decoded->GetPixel(7, 7);
				assertTrue(std::abs(int(color & 255) - 192) <= 5 && std::abs(int((color >> 16) & 255) - 32) <= 5);
				assertTrue((color >> 24) == 255);
			});
			registerTest("JPEGGrey", "Encode a grayscale image and decode to grayscale", mandatory, [this]() {
				auto image = canvas(grey, 8, 8);
				image->Clear(90);
				auto data = jpegBytes(own(image->CreateJPEGImage(nullptr)).get());
				auto decoded = own(Image::createFromJPEG(data.data(), data.size(), 96, 96, grey));
				assertTrue(std::abs(int(decoded->GetPixel(0, 0)) - 90) <= 3);
			});
			registerTest("JPEGPacked", "Round trip uniform packed black pixels", mandatory, [this]() {
				auto image = canvas(packed, 8, 8);
				image->Clear(0);
				auto data = jpegBytes(own(image->CreateJPEGImage(nullptr)).get());
				auto decoded = own(Image::createFromJPEG(data.data(), data.size(), 96, 96, packed));
				assertTrue(decoded->GetPixel(7, 7) == 0);
			});
			registerTest("JPEGInvalid", "Map empty and malformed JPEG input to SDK errors", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDJPEGDATA, [&]() { own(Image::createFromJPEG(nullptr, 0, 96, 96, rgb)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDJPEGDATA, [&]() { own(Image::createFromJPEG(colors24.data(), colors24.size(), 96, 96, rgb)); });
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerImageProcessingTests()
{
	registerTestGroup(std::make_shared<CImagePixelsTests>());
	registerTestGroup(std::make_shared<CImageCodecsTests>());
}
