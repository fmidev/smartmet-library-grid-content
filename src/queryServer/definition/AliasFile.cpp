#include "AliasFile.h"
#include <grid-files/common/GeneralFunctions.h>
#include <iostream>


namespace SmartMet
{
namespace QueryServer
{


/*! \brief Query Server: Constructor. */

AliasFile::AliasFile()
{
  try
  {
    mDuplicatesAllowed = false;
    mLastModified = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Constructor. */

AliasFile::AliasFile(const std::string& filename)
{
  try
  {
    mFilename = filename;
    mDuplicatesAllowed = false;
    mLastModified = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Constructor. */

AliasFile::AliasFile(const std::string& filename,bool duplicatesAllowed)
{
  try
  {
    mFilename = filename;
    mDuplicatesAllowed = duplicatesAllowed;
    mLastModified = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*
AliasFile::AliasFile(const AliasFile& aliasFile)
{
  try
  {
    mFilename = aliasFile.mFilename;
    mAliasList = aliasFile.mAliasList;
    mDuplicatesAllowed  = aliasFile.mDuplicatesAllowed;
    mLastModified = aliasFile.mLastModified;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}
*/



/*! \brief Query Server: Destructor. */

AliasFile::~AliasFile()
{
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Query Server: Init. */

void AliasFile::init()
{
  try
  {
    if (!mAliasList.empty())
      return; // Already initialized

    AutoWriteLock lock(&mModificationLock);
    loadFile();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Init. */

void AliasFile::init(const std::string& filename)
{
  try
  {
    mFilename = filename;
    init();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Init. */

void AliasFile::init(const std::string& filename,bool duplicatesAllowed)
{
  try
  {
    mDuplicatesAllowed  = duplicatesAllowed;
    mFilename = filename;
    init();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Check updates. */

bool AliasFile::checkUpdates()
{
  try
  {
    time_t tt = getFileModificationTime(mFilename.c_str());
    if (tt == mLastModified  ||  (tt+3) >= time(nullptr))
      return false;

    AutoWriteLock lock(&mModificationLock);
    if (tt != mLastModified  &&  (tt+3) < time(nullptr))
    {
      loadFile();
      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief Query Server: Get alias. */

bool AliasFile::getAlias(const std::string& name,std::string& alias)
{
  try
  {
    AutoReadLock lock(&mModificationLock);

    if (!mDuplicatesAllowed)
    {
      auto a = mAliasList.find(toLowerString(name));
      if (a != mAliasList.end())
      {
        alias = a->second.mAliasString;
        return true;
      }
      return false;
    }

    for (auto& it : mAliasVector)
    {
      if (strcasecmp(it.mName.c_str(),name.c_str()) == 0)
      {
        alias = it.mAliasString;
        return true;
      }
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Replace alias. */

bool AliasFile::replaceAlias(const std::string& name,std::string& alias)
{
  try
  {
    auto p1 = name.find("$(");
    if (p1 == std::string::npos)
      return false;

    auto p2 = name.find(')',p1);
    if (p2 == std::string::npos)
      return false;

    std::string n = name.substr(p1+2,p2-p1-2);
    std::string a;
    if (getAlias(n,a))
    {
      alias = name;
      alias.replace(p1,p2-p1+1,a);

      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Get alias list. */

void AliasFile::getAliasList(const std::string& name,std::vector<std::string>& aliasList)
{
  try
  {
    AutoReadLock lock(&mModificationLock);

    if (!mDuplicatesAllowed)
    {
      auto a = mAliasList.find(toLowerString(name));
      if (a != mAliasList.end())
      {
        aliasList.emplace_back(a->second.mAliasString);
      }
      return;
    }

    for (auto& it : mAliasVector)
    {
      if (strcasecmp(it.mName.c_str(),name.c_str()) == 0)
        aliasList.emplace_back(it.mAliasString);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





namespace
{

/*! \brief Read a line and its continuation lines (ending with a backslash) into the buffer. Returns false at the end of the file. */

bool readContinuedLine(FILE *file,char *st,size_t size,uint& lineCount)
{
  char *pp = st;
  bool ind = true;
  while (ind)
  {
    ind = false;
    // Continuation lines are read after the previous ones: only the rest of the buffer is
    // available. (Passing the whole buffer size overflowed it with long continued lines.)
    const int space = static_cast<int>(size - (pp - st));
    if (space > 1  &&  fgets(pp,space,file) != nullptr)
    {
      lineCount++;
      char *p = strstr(pp,"\n");
      if (p != nullptr  &&  p > pp)
      {
        p--;
        if (*p == '\\')
        {
          pp = p;
          ind = true;
        }
      }
    }
    else
    {
      pp[0] = '\n';
      return false;
    }
  }
  return true;
}

}  // namespace




/*! \brief Query Server: Add the alias of a "name:alias" line (lineCount is used in the duplicate warning). */

void AliasFile::addAliasLine(char *st,uint lineCount)
{
  try
  {
    char *p = strstr(st,":");
    if (p != nullptr)
    {
      *p = '\0';
      p++;
      Alias rec;

      rec.mName = st;
      rec.mAliasString = p;

      if (!rec.mName.empty()  &&  !rec.mAliasString.empty())
      {
        if (!mDuplicatesAllowed)
        {
          auto alias = mAliasList.find(toLowerString(rec.mName));
          if (alias != mAliasList.end())
          {
            std::cout << "#### ALIAS '" << rec.mName << "' ALREADY DEFINED (" << mFilename << ":" << lineCount << ")\n";
          }
          else
          {
            mAliasList.insert(std::pair<std::string,Alias>(toLowerString(rec.mName),rec));
          }
        }
        else
        {
          mAliasVector.emplace_back(rec);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief Query Server: Load file. */

void AliasFile::loadFile()
{
  try
  {
    FILE *file = fopen(mFilename.c_str(),"re");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot open the alias file!");
      exception.addParameter("Filename",mFilename);
      throw exception;
    }

    mAliasList.clear();
    mAliasVector.clear();

    char st[30000];

    uint lineCount = 0;
    bool readOk = true;
    while (readOk)
    {
      readOk = readContinuedLine(file,st,sizeof(st),lineCount);

      if (readOk && st[0] != '#')
      {
        char *p = strstr(st,"\n");
        if (p != nullptr)
        {
          while (p >= st && (unsigned char)*p < ' ')
          {
            *p = '\0';
            p--;
          }
        }

        addAliasLine(st,lineCount);
      }
    }
    (void)fclose(file);

    mLastModified = getFileModificationTime(mFilename.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





/*! \brief Query Server: Print. */

void AliasFile::print(std::ostream& stream,uint level,uint optionFlags)
{
  try
  {
    stream << space(level) << "AliasFileCollection\n";
    for (auto& it : mAliasList)
      it.second.print(stream,level+1,optionFlags);

    for (auto& it : mAliasVector)
      it.print(stream,level+1,optionFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




}  // namespace QueryServer
}  // namespace SmartMet
