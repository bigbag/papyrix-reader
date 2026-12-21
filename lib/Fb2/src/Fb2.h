/**
 * Fb2.h
 *
 * FictionBook 2.0 XML e-book handler for PapyriX Reader
 * Provides EPUB-like interface for FB2 file handling
 */

#pragma once

#include <HomeThumbnail.h>
#include <expat.h>

#include <bitset>
#include <climits>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class ImageBlock;
struct RenderConfig;

/**
 * Fb2 File Handler
 *
 * Handles FB2 file loading, XML parsing, and metadata extraction.
 */
class Fb2 {
 public:
  struct TocItem {
    std::string title;
    int sectionIndex = -1;  // Sequential section number (0-based)
  };

  struct SectionOffset {
    uint32_t startOffset = 0;
    uint32_t endOffset = 0;
  };

 private:
  std::string filepath;
  std::string extractedPath_;
  std::string cachePath;
  std::string title;
  std::string author;
  std::string coverRef;
  std::string coverContentType;
  std::string language;
  int64_t coverBinaryOffset_ = -1;  // Byte offset of cover <binary> tag (-1 = not found)
  size_t fileSize;
  uint32_t sourceFingerprint_ = 0;
  bool loaded;
  bool cacheFull_ = false;
  std::vector<SectionOffset> sectionOffsets_;
  std::vector<uint8_t> omittedDepths_;
  std::vector<SectionOffset> introductions_;

  // XML parsing state
  size_t bomSkip_ = 0;
  uint32_t prologBytes_ = 0;
  const char* explicitEncoding_ = nullptr;

  // Metadata extraction state
  bool inBookTitle = false;
  bool inAuthor = false;
  bool inTitleInfo = false;
  bool inCoverPage = false;
  bool inLang = false;

  // Body tracking (for TOC section counting)
  bool inBody = false;
  int bodyCount_ = 0;

  // TOC extraction state (tocItems_ used only during initial parse, then freed)
  std::vector<TocItem> tocItems_;
  // Lazy TOC: compact LUT of file offsets into meta.bin (4 bytes/entry vs ~68 bytes/entry)
  std::vector<uint32_t> tocLut_;
  uint16_t tocItemCount_ = 0;
  int sectionCounter_ = 0;
  static constexpr int kMaxSections = 500;
  std::bitset<kMaxSections> parentSections_;
  int lastSectionDepth_ = 0;
  bool inSectionTitle_ = false;
  int sectionTitleDepth_ = 0;
  std::string currentSectionTitle_;

  // XML callbacks
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL endElement(void* userData, const XML_Char* name);
  static void XMLCALL characterData(void* userData, const XML_Char* s, int len);

  // Helper methods
  struct Scan;
  bool prepareArchive(const std::function<bool()>& shouldAbort, uint32_t reserveBytes);
  bool parseXmlStream(bool* indexed, const std::function<bool()>& shouldAbort);
  bool scanBook(Scan& scan, uint8_t* buffer, size_t chunkSize, const std::function<bool()>& shouldAbort = {}) const;
  void filterNestedSections();
  uint32_t rangeChecksum() const;
  uint32_t imageOffset(const std::string& id, const std::function<bool()>& shouldAbort, bool repair, bool& retry) const;
  void postProcessMetadata();
  bool loadMetaCache(bool metadataOnly, bool& sameSource);
  bool saveMetaCache();
  std::string metaCachePath() const;

 public:
  explicit Fb2(std::string filepath, const std::string& cacheDir);

  /**
   * Load FB2 file (verify existence and parse metadata)
   * @return true on success
   */
  bool load(const std::function<bool()>& shouldAbort = {}, uint32_t reserveBytes = 0);
  bool cacheFull() const { return cacheFull_; }

  /**
   * Load only metadata (title, author, language, cover ref) without scanning sections
   * or generating section files. For archives, read only cached metadata.
   * @return true on success
   */
  bool loadMetadataOnly(const std::function<bool()>& shouldAbort = {});

  /**
   * Clear cached data
   * @return true on success
   */
  bool clearCache() const;

  /**
   * Setup cache directory
   */
  void setupCacheDir() const;

  // Path accessors
  const std::string& getCachePath() const { return cachePath; }
  const std::string& getPath() const { return filepath; }
  const std::string& getSourcePath() const { return extractedPath_.empty() ? filepath : extractedPath_; }
  uint32_t sourceFingerprint() const { return sourceFingerprint_; }
  uint32_t layoutFingerprint() const { return sourceFingerprint_ ^ 0x46424C01u; }
  const char* xmlEncoding() const { return explicitEncoding_; }
  std::shared_ptr<ImageBlock> loadImage(const std::string& id, const RenderConfig& config,
                                        const std::function<bool()>& shouldAbort, bool repair, bool& retry) const;

  // Metadata
  const std::string& getTitle() const { return title; }
  const std::string& getAuthor() const { return author; }
  const std::string& getLanguage() const { return language; }
  size_t getFileSize() const { return fileSize; }

  // Cover image support
  std::string getCoverBmpPath() const;
  bool generateCoverBmp(bool use1BitDithering = false, const std::function<bool()>& shouldAbort = nullptr) const;

  /**
   * Read content from file at specified offset
   * @param buffer Output buffer
   * @param offset Byte offset in file
   * @param length Number of bytes to read
   * @return Number of bytes actually read
   */
  size_t readContent(uint8_t* buffer, size_t offset, size_t length) const;

  /**
   * Extract embedded cover image from FB2 <binary> element to file
   * @param outputPath Path to write the decoded image
   * @return true on success
   */
  bool extractEmbeddedCover(const std::string& outputPath, const std::function<bool()>& shouldAbort = nullptr,
                            bool* transientFailure = nullptr) const;

  /**
   * Find a cover image in the same directory as the FB2 file
   * @return Path to cover image, or empty string if not found
   */
  std::string findCoverImage(const std::function<bool()>& shouldAbort = nullptr,
                             const std::function<bool(const std::string&)>& accept = nullptr) const;

  // Check if file is loaded
  bool isLoaded() const { return loaded; }

  // TOC access (lazy: reads from cache file on demand)
  uint16_t tocCount() const { return tocItemCount_; }
  TocItem getTocItem(uint16_t index) const;
  bool readToc(const std::function<void(const char*, uint16_t)>& visit) const;

  // Section access (for per-section spine emulation)
  uint16_t getSectionCount() const { return static_cast<uint16_t>(sectionOffsets_.size()); }
  int getSectionForTocEntry(int tocIndex) const;
  const std::vector<SectionOffset>& getSectionOffsets() const { return sectionOffsets_; }
  uint8_t omittedDepth(size_t section) const { return omittedDepths_[section]; }
  const std::vector<SectionOffset>& getIntroductions() const { return introductions_; }
  size_t sectionBytes(size_t section, size_t* firstIntro = nullptr) const;
  uint32_t prologBytes() const { return prologBytes_; }
};
