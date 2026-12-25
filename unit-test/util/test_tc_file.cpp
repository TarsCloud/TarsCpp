//
// Created by jarod on 2020/2/20.
//

#include "util/tc_file.h"
#include "util/tc_config.h"
#include "util/tc_mmap.h"
#include "gtest/gtest.h"

using namespace tars;

class UtilFileTest : public testing::Test
{
public:
    //添加日志
    static void SetUpTestCase()
    {
//        cout<<"SetUpTestCase"<<endl;
    }
    static void TearDownTestCase()
    {
//        cout<<"TearDownTestCase"<<endl;
    }
    virtual void SetUp()   //TEST跑之前会执行SetUp
    {
//        cout<<"SetUp"<<endl;
    }
    virtual void TearDown() //TEST跑完之后会执行TearDown
    {
//        cout<<"TearDown"<<endl;
    }
};

TEST_F(UtilFileTest, file)   //此时使用的是TEST_F宏
{
    string file = "./test.dat";
    string data = "helloword";
    data[3] = '\0';

    TC_File::save2file(file, data);
    size_t fileSize = TC_File::getFileSize(file);
//    cout << "file size:" << fileSize  << endl;
    ASSERT_TRUE(fileSize == data.size());

    string load = TC_File::load2str(file);
//    cout << "load file size:" << load.size() << endl;
    ASSERT_TRUE(load == data);

    bool fileExists = TC_File::isFileExist(file, S_IFREG);
//    cout << "file exists:" << fileExists << endl;
    ASSERT_TRUE(fileExists);

    string dir = "test";
    TC_File::makeDir(dir);

	fileExists = TC_File::isFileExist(dir, S_IFDIR);
//	cout << "dir exists:" << fileExists << endl;
	ASSERT_TRUE(fileExists);

	string newFile = dir + FILE_SEP + file;
	TC_File::save2file(newFile, data);
	fileExists = TC_File::isFileExist(newFile, S_IFREG);
//	cout << "newFile exists:" << fileExists << endl;
	ASSERT_TRUE(fileExists);

	TC_File::makeDir(dir + FILE_SEP + "test1");
	TC_File::makeDir(dir + FILE_SEP + "test2");

	vector<string> v;
	TC_File::listDirectory(dir, v, true);
//	cout << "listDirectory:" << endl;
//	for(auto s : v)
//	{
//		cout << "    " << s << endl;
//	}

	TC_File::removeFile(dir, true);
	fileExists = TC_File::isFileExist(file, S_IFDIR);
//	cout << "dir exists:" << fileExists << endl;
	ASSERT_TRUE(!fileExists);
}

#if TARGET_PLATFORM_WINDOWS
TEST_F(UtilFileTest, unicodeUtf8PathSupportsFileLifecycleAndMmap)
{
    const string root = u8"tars_中文路径_文件测试";
    const string nested = root + FILE_SEP + u8"子目录";
    const string source = nested + FILE_SEP + u8"源文件.txt";
    const string copied = nested + FILE_SEP + u8"复制文件.txt";
    const string renamed = nested + FILE_SEP + u8"重命名文件.txt";
    const string mapped = nested + FILE_SEP + u8"映射文件.dat";

    TC_File::removeFile(root, true);
    ASSERT_TRUE(TC_File::makeDirRecursive(nested));

    TC_File::save2file(source, u8"中文内容");
    ASSERT_EQ(u8"中文内容", TC_File::load2str(source));
    ASSERT_TRUE(TC_File::isFileExist(source));

    vector<string> entries;
    TC_File::listDirectory(nested, entries, false, false);
    ASSERT_NE(entries.end(), find(entries.begin(), entries.end(), source));

    TC_File::copyFile(source, copied, false);
    ASSERT_EQ(u8"中文内容", TC_File::load2str(copied));
    ASSERT_EQ(0, TC_File::renameFile(copied, renamed));
    ASSERT_TRUE(TC_File::isFileExist(renamed));

    {
        TC_Mmap mmap;
        mmap.mmap(mapped.c_str(), 1024);
        memcpy(mmap.getPointer(), "ok", 3);
    }
    ASSERT_TRUE(TC_File::isFileExist(mapped));

    ASSERT_EQ(0, TC_File::removeFile(root, true));
}
#endif

// Focused verification of Chinese (non-ASCII) directory support on Windows:
// create / traverse / list / remove directory trees whose names are pure
// Chinese or mixed, and ensure UTF-8 path names round-trip without mojibake.
// All mkdir calls use fresh paths on purpose, so they never hit the
// ANSI-stat fallback inside TC_File::makeDir (which only matters when a
// directory already exists).
#if TARGET_PLATFORM_WINDOWS
TEST_F(UtilFileTest, unicodeChineseDirectoryLifecycle)
{
	string file = "D:\\玻片目录\\DT4PH052701.svs";
	bool fileExists = TC_File::isFileExist(file, S_IFREG);
	ASSERT_TRUE(fileExists);

    const string root        = u8"中文目录";
    const string nested      = root + FILE_SEP + u8"子目录";
    const string deepNested  = nested + FILE_SEP + u8"更深的目录";
    const string subDirName  = u8"目录ABC";
    const string fileInCnDir = deepNested + FILE_SEP + u8"测试文件.txt";

    // clean start (a previous failed run might have left the tree behind)
	TC_File::makeDirRecursive(root);
    ASSERT_EQ(0, TC_File::removeFile(root, true));

    // 1) recursive creation of a pure-Chinese directory tree (all fresh)
    ASSERT_TRUE(TC_File::makeDirRecursive(deepNested));
    ASSERT_TRUE(TC_File::isFileExist(root, S_IFDIR));
    ASSERT_TRUE(TC_File::isFileExist(nested, S_IFDIR));
    ASSERT_TRUE(TC_File::isFileExist(deepNested, S_IFDIR));

    // 2) single pure-Chinese directory creation
    const string single = u8"独立中文目录";
	TC_File::makeDirRecursive(single);
    ASSERT_EQ(0, TC_File::removeFile(single, true));
    ASSERT_TRUE(TC_File::makeDir(single));
    ASSERT_TRUE(TC_File::isFileExist(single, S_IFDIR));
    ASSERT_EQ(0, TC_File::removeFile(single, true));

    // 3) a mixed-name sub directory inside a Chinese directory
    ASSERT_TRUE(TC_File::makeDir(deepNested + FILE_SEP + subDirName));
    ASSERT_TRUE(TC_File::isFileExist(deepNested + FILE_SEP + subDirName, S_IFDIR));

    // 4) write + read a file located inside a Chinese directory
    TC_File::save2file(fileInCnDir, u8"中文内容_abc");
    ASSERT_TRUE(TC_File::isFileExist(fileInCnDir, S_IFREG));
    ASSERT_EQ(u8"中文内容_abc", TC_File::load2str(fileInCnDir));

    // 5) scanDir returns entries with exact UTF-8 names (no mojibake)
    {
        vector<string> entries;
        size_t count = TC_File::scanDir(deepNested, entries, NULL, 0, true);
        ASSERT_EQ(2u, count);
        ASSERT_NE(entries.end(), find(entries.begin(), entries.end(), u8"测试文件.txt"));
        ASSERT_NE(entries.end(), find(entries.begin(), entries.end(), subDirName));
    }

    // 6) recursive listDirectory keeps the exact Chinese paths
    {
        vector<string> all;
        TC_File::listDirectory(root, all, true, false);
        bool foundFile = false;
        bool foundSubDir = false;
        for (const auto &p : all)
        {
            if (TC_File::extractFileName(p) == u8"测试文件.txt") foundFile = true;
            if (TC_File::extractFileName(p) == subDirName)        foundSubDir = true;
        }
        ASSERT_TRUE(foundFile);
        ASSERT_TRUE(foundSubDir);
    }

    // 7) non-recursive removal of an empty Chinese directory
    ASSERT_EQ(0, TC_File::removeFile(deepNested + FILE_SEP + subDirName, false));
    ASSERT_TRUE(!TC_File::isFileExist(deepNested + FILE_SEP + subDirName, S_IFDIR));

    // 8) recursive removal of the whole Chinese directory tree
    ASSERT_EQ(0, TC_File::removeFile(root, true));
    ASSERT_TRUE(!TC_File::isFileExist(root, S_IFDIR));
}
#endif

TEST_F(UtilFileTest, simplifyDirectory)
{
#if TARGET_PLATFORM_WINDOWS
//    cout << "simplifyDirectory:" << TC_File::simplifyDirectory("/./ab/tt//t///t//../tt/") << endl;

	ASSERT_TRUE(TC_File::simplifyDirectory("/./ab/tt//t///t//../tt/") == "ab\\tt\\t\\tt");
//	cout << "simplifyDirectory:" << TC_File::simplifyDirectory("c:/ab/tt//t///t//../tt/") << endl;
	ASSERT_TRUE(TC_File::simplifyDirectory("c:/ab/tt//t///t//../tt/") == "c:\\ab\\tt\\t\\tt");
#else

//	cout << "simplifyDirectory:" << TC_File::simplifyDirectory("/./ab/tt//t///t//../tt/") << endl;
	ASSERT_TRUE(TC_File::simplifyDirectory("/./ab/tt//t///t//../tt/") == "/ab/tt/t/tt");
//	cout << "simplifyDirectory:" << TC_File::simplifyDirectory("/ab/tt//t///t//../tt/") << endl;
	ASSERT_TRUE(TC_File::simplifyDirectory("/ab/tt//t///t//../tt/") == "/ab/tt/t/tt");
#endif
}

TEST_F(UtilFileTest, nameAndPath)
{

	ASSERT_TRUE(TC_File::extractFileExt("/usr/local/app/bin.exe") == "exe");
	ASSERT_TRUE(TC_File::extractFileExt("/usr/local/app/bin") == "");
	ASSERT_TRUE(TC_File::extractFileExt("/usr/local/app.dir/bin.exe") == "exe");
	ASSERT_TRUE(TC_File::extractFileExt("c:\\usr\\local\\app.dir\\bin.exe") == "exe");
	ASSERT_TRUE(TC_File::extractFileExt("c:\\usr\\local\\app.dir\\bin") == "");

	ASSERT_TRUE(TC_File::extractFileName("/usr/local/app/bin.exe") == "bin.exe");
	ASSERT_TRUE(TC_File::extractFileName("/usr/local/app/bin") == "bin");
	ASSERT_TRUE(TC_File::extractFileName("/usr/local/app.dir/bin.exe") == "bin.exe");
	ASSERT_TRUE(TC_File::extractFileName("c:\\usr\\local\\app.dir\\bin.exe") == "bin.exe");
	ASSERT_TRUE(TC_File::extractFileName("c:\\usr\\local\\app.dir\\bin") == "bin");
	ASSERT_TRUE(TC_File::extractFileName("bin.exe") == "bin.exe");

	ASSERT_TRUE(TC_File::extractFilePath("/usr/local/app/bin.exe") == "/usr/local/app/");
	ASSERT_TRUE(TC_File::extractFilePath("/usr/local/app/bin") == "/usr/local/app/");
	ASSERT_TRUE(TC_File::extractFilePath("/usr/local/app.dir/bin.exe") == "/usr/local/app.dir/");
	ASSERT_TRUE(TC_File::extractFilePath("c:\\usr\\local\\app.dir\\bin.exe") == "c:\\usr\\local\\app.dir\\");
	ASSERT_TRUE(TC_File::extractFilePath("c:\\usr\\local\\app.dir\\bin") == "c:\\usr\\local\\app.dir\\");
	ASSERT_TRUE(TC_File::extractFilePath("temp.gif") == string(".") + FILE_SEP);

	ASSERT_TRUE(TC_File::excludeFileExt("/usr/local/app/bin.exe") == "/usr/local/app/bin");

	ASSERT_TRUE(TC_File::excludeFileExt("/usr/local/app/bin") == "/usr/local/app/bin");
	ASSERT_TRUE(TC_File::excludeFileExt("/usr/local/app.dir/bin.exe") == "/usr/local/app.dir/bin");
	ASSERT_TRUE(TC_File::excludeFileExt("c:\\usr\\local\\app.dir\\bin.exe") == "c:\\usr\\local\\app.dir\\bin");
	ASSERT_TRUE(TC_File::excludeFileExt("c:\\usr\\local\\app.dir\\bin") == "c:\\usr\\local\\app.dir\\bin");
	ASSERT_TRUE(TC_File::excludeFileExt("temp.gif") == "temp");
}

#define CONFIG "<tars> \r\n \
<application>\r\n \
<volumes>\r\n \
/Volumes/MyData/centos/=/data\r\n \
/Volumes/MyData/=/mnt/data\r\n \
</volumes>\r\n\
<ports>\r\n\
8080/tcp=0.0.0.0:8080\r\n \
8081/tcp=0.0.0.0:8081\r\n \
</ports>\r\n \
</application>\r\n \
</tars>"

TEST_F(UtilFileTest, config)
{
	TC_Config conf;
	conf.parseString(CONFIG);

	auto volumes = conf.getDomainKey("/tars/application/volumes");

	ASSERT_TRUE(volumes.size() == 2);
}

TEST_F(UtilFileTest, join)
{
    string v1 = TC_File::joinPaths("abc", string("def"), string("ddd"));

    ASSERT_TRUE(v1 == string("abc") + FILE_SEP + "def" + FILE_SEP + "ddd");
}

TEST_F(UtilFileTest, scanDir_default)
{
	vector<string> files;
	size_t count = TC_File::scanDir(".", files);

	ASSERT_TRUE(count > 0);
	ASSERT_TRUE(count == files.size());

	for (size_t i = 0; i < files.size(); ++i)
	{
		ASSERT_TRUE(files[i].at(0) != '.');
	}
}

TEST_F(UtilFileTest, scanDir_ignoreHide_false)
{
	const string dir = "test_scanDir_ignoreHide_false";
	TC_File::removeFile(dir, true);
	ASSERT_TRUE(TC_File::makeDir(dir));
	TC_File::save2file(dir + FILE_SEP + "normal.txt", "content");
	TC_File::save2file(dir + FILE_SEP + ".hidden.txt", "hidden");

	vector<string> files;
	size_t count = TC_File::scanDir(dir, files, NULL, 0, false);

	ASSERT_EQ(count, 2);
	ASSERT_EQ(count, files.size());

	bool hasNormal = false;
	bool hasHidden = false;

	for (size_t i = 0; i < files.size(); ++i)
	{
		if (files[i] == "normal.txt")
		{
			hasNormal = true;
		}
		if (files[i].at(0) == '.' && files[i] != "." && files[i] != "..")
		{
			hasHidden = true;
		}
	}

	ASSERT_TRUE(hasNormal);
	ASSERT_TRUE(hasHidden);

	TC_File::removeFile(dir, true);
}

TEST_F(UtilFileTest, scanDir_maxSize)
{
    const string dir = "test_scanDir_maxSize";
    TC_File::removeFile(dir, true);
    ASSERT_TRUE(TC_File::makeDir(dir));
    for (int i = 0; i < 12; ++i)
        TC_File::save2file(dir + FILE_SEP + std::to_string(i), "content");

    vector<string> files;
    for (size_t limit : {5u, 10u})
    {
        EXPECT_EQ(limit, TC_File::scanDir(dir, files, nullptr, limit, true));
        EXPECT_EQ(limit, files.size());
    }
    TC_File::removeFile(dir, true);
}

TEST_F(UtilFileTest, scanDir_callback)
{
    const string dir = "test_scanDir_callback";
    TC_File::removeFile(dir, true);
    ASSERT_TRUE(TC_File::makeDir(dir));
    ASSERT_TRUE(TC_File::makeDir(dir + FILE_SEP + "child"));
    TC_File::save2file(dir + FILE_SEP + "normal.txt", "content");

    vector<string> files;
    auto selectOnlyDirs = [](const struct dirent* ent) -> int {
        return ent->d_type == 4;
    };
    EXPECT_EQ(1u, TC_File::scanDir(dir, files, selectOnlyDirs, 0, true));
    EXPECT_EQ(vector<string>{"child"}, files);
    TC_File::removeFile(dir, true);
}

TEST_F(UtilFileTest, scanDir_callback_with_ignoreHide)
{
	const string dir = "test_scanDir_callback_ignoreHide";
	TC_File::removeFile(dir, true);
	ASSERT_TRUE(TC_File::makeDir(dir));
	TC_File::save2file(dir + FILE_SEP + "normal.txt", "content");
	TC_File::save2file(dir + FILE_SEP + ".hidden.txt", "hidden");

	vector<string> files;

	auto selectAll = [](const struct dirent* ent) -> int {
		(void)ent;
		return 1;
	};

	size_t count1 = TC_File::scanDir(dir, files, selectAll, 0, true);
	size_t count2 = TC_File::scanDir(dir, files, selectAll, 0, false);

	ASSERT_EQ(count1, 1);
	ASSERT_EQ(count2, 2);
	ASSERT_EQ(count2, files.size());

	TC_File::removeFile(dir, true);
}

TEST_F(UtilFileTest, scanDir_sorted)
{
	vector<string> files1;
	TC_File::scanDir(".", files1, NULL, 0, true);

	vector<string> files2;
	TC_File::scanDir(".", files2, NULL, 0, true);

	ASSERT_TRUE(files1.size() == files2.size());

	for (size_t i = 0; i < files1.size(); ++i)
	{
		ASSERT_TRUE(files1[i] == files2[i]);
	}
}

TEST_F(UtilFileTest, scanDir_empty_directory)
{
	string dir = "test_scanDir_empty";
	TC_File::makeDir(dir);

	vector<string> files;
	size_t count = TC_File::scanDir(dir, files);

	ASSERT_TRUE(count == 0);
	ASSERT_TRUE(files.size() == 0);

	TC_Port::rmdir(dir.c_str());
}

TEST_F(UtilFileTest, scanDir_with_hidden_files)
{
	string dir = "test_scanDir_hidden";
	TC_File::makeDir(dir);

	TC_File::save2file(dir + FILE_SEP + "normal.txt", "content");
	TC_File::save2file(dir + FILE_SEP + ".hidden.txt", "hidden");

	vector<string> files;
	size_t count = TC_File::scanDir(dir, files, NULL, 0, true);

	ASSERT_TRUE(count == 1);
	ASSERT_TRUE(files.size() == 1);
	ASSERT_TRUE(files[0] == "normal.txt");

	files.clear();
	count = TC_File::scanDir(dir, files, NULL, 0, false);

	ASSERT_TRUE(count >= 2);
	bool hasNormal = false;
	bool hasHidden = false;
	for (size_t i = 0; i < files.size(); ++i)
	{
		if (files[i] == "normal.txt")
		{
			hasNormal = true;
		}
		if (files[i] == ".hidden.txt")
		{
			hasHidden = true;
		}
	}
	ASSERT_TRUE(hasNormal);
	ASSERT_TRUE(hasHidden);

	TC_File::removeFile(dir + FILE_SEP + "normal.txt", false);
	TC_File::removeFile(dir + FILE_SEP + ".hidden.txt", false);
	TC_Port::rmdir(dir.c_str());
}

TEST_F(UtilFileTest, scanDir_consistency_with_listDirectory)
{
	string dir = "test_scanDir_consistency";
	TC_File::makeDir(dir);

	TC_File::save2file(dir + FILE_SEP + "file1.txt", "content1");
	TC_File::save2file(dir + FILE_SEP + "file2.txt", "content2");
	TC_File::save2file(dir + FILE_SEP + ".hidden.txt", "hidden");
	TC_File::makeDir(dir + FILE_SEP + "subdir");

	vector<string> scanResult;
	TC_File::scanDir(dir, scanResult, NULL, 0, true);

	cout << TC_Common::tostr(scanResult.begin(), scanResult.end()) << endl;

	vector<string> listResult;
	TC_File::listDirectory(dir, listResult, false, true);

	cout << TC_Common::tostr(listResult.begin(), listResult.end()) << endl;

	ASSERT_TRUE(scanResult.size() == listResult.size());

	for (size_t i = 0; i < scanResult.size(); ++i)
	{
		bool found = false;
		for (size_t j = 0; j < listResult.size(); ++j)
		{
			string fileName = TC_File::extractFileName(listResult[j]);
			if (fileName == scanResult[i])
			{
				found = true;
				break;
			}
		}
		ASSERT_TRUE(found);
	}

	TC_File::removeFile(dir + FILE_SEP + "file1.txt", false);
	TC_File::removeFile(dir + FILE_SEP + "file2.txt", false);
	TC_File::removeFile(dir + FILE_SEP + ".hidden.txt", false);
	TC_Port::rmdir((dir + FILE_SEP + "subdir").c_str());
	TC_Port::rmdir(dir.c_str());
}

TEST_F(UtilFileTest, remove)
{
	int ret = TC_File::removeFile("VitaSees.HomepageServer", true);

	cout << "remove file ret:" << ret << ", " << TC_Exception::getSystemError() << endl;

}
