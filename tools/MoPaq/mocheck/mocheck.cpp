#include "pch.h"

static char sgszBanner[] = "\nMOCHECK Archive Verification Utility   Version 4.00  " __DATE__ "\n"
                           "Copyright (C) 1996-2001, Blizzard Entertainment.  All rights reserved.\n\n";

static bool bSuccess    = true;
static bool bCheckFiles = false;

















//===========================================================================
void CheckFile (char *relativepath, char *absolutepath) {
  HSFILE mpqfile;
  if (!SFileOpenFile(relativepath,&mpqfile)) {
    printf("File %s: ",relativepath);
    printf("Unable to open MPQ version of file!\n");
    bSuccess = false;
    return;
  }
  HOSFILE realfile = OsCreateFile(absolutepath,
                                  GENERIC_READ,
                                  FILE_SHARE_READ,
                                  OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN);
  if (realfile == (HOSFILE)INVALID_HANDLE_VALUE) {
    printf("File %s: ",relativepath);
    printf("Unable to open disk version of file!\n");
    bSuccess = false;
    return;
  }
  if (OsGetFileSize(realfile,0) != SFileGetFileSize(mpqfile,NULL)) {
    printf("File %s: ",relativepath);
    printf("File sizes don't match!\n");
    bSuccess = false;
    return;
  }
  DWORD  size     = (DWORD)OsGetFileSize(realfile,0);
  LPVOID realdata = SMemAlloc(size,__FILE__,__LINE__,0);
  LPVOID mpqdata  = SMemAlloc(size,__FILE__,__LINE__,0);
  DWORD  bytesread;
  if (!realdata && !mpqdata) {
    printf("Out of memory!\n");
    bSuccess = false;
    StormExitProcess(1);
  }
  if (!OsReadFile(realfile,realdata,size,&bytesread)) {
    printf("File %s: ",relativepath);
    printf("Error reading disk version of file!\n");
    bSuccess = false;
    return;
  }
  if (!SFileReadFile(mpqfile,mpqdata,size,NULL,NULL)) {
    printf("File %s: ",relativepath);
    printf("Error reading MPQ version of file!\n");
    bSuccess = false;
    return;
  }
  if (memcmp(realdata,mpqdata,size)) {
    printf("File %s: ",relativepath);
    printf("Files don't match! Creating image \"dump.dat\".\n");
    bSuccess = false;
    HOSFILE dumpfile = OsCreateFile("dump.dat",
                                    GENERIC_WRITE,
                                    0,
                                    CREATE_ALWAYS,
                                    0);
    DWORD dumpbytes;
    OsWriteFile(dumpfile,mpqdata,size,&dumpbytes);
    OsCloseFile(dumpfile);
    return;
  }
  if (size >= 4)
    for (int loop = 0; loop < 10; ++loop) {
      unsigned offset = abs(rand()) % size;
      unsigned length = abs(rand()) % (size / 4) + 1;
      if (offset+length <= size) {
        SFileSetFilePointer(mpqfile,offset,NULL,FILE_BEGIN);
        bcClear((LPBYTE)mpqdata+offset,length);
        if (!SFileReadFile(mpqfile,(LPBYTE)mpqdata+offset,length,NULL,NULL)) {
          printf("File %s: ",relativepath);
          printf("Error reading MPQ version of file during seek test!\n");
          bSuccess = false;
          return;
        }
      }
    }

  if (memcmp(realdata,mpqdata,size)) {
    printf("File %s: ",relativepath);
    printf("Seek test failed!\n");
    bSuccess = false;
    return;
  }
  SMemFree(mpqdata,__FILE__,__LINE__,0);
  SMemFree(realdata,__FILE__,__LINE__,0);
  OsCloseFile(realfile);
  SFileCloseFile(mpqfile);
}

//===========================================================================
void ProcessDirectory (char *basedirectory, char *directory, char *filename) {
  OsIterateFiles(directory,filename,
    [&](const OS_FILE_DATA64 &finddata) {
      if (finddata.attributes & FILE_ATTRIBUTE_DIRECTORY) {
        char newdirectory[MAX_PATH];
        SStrPrintf(newdirectory,"%s%s\\",directory,finddata.name);
        ProcessDirectory(basedirectory,newdirectory,filename);
      }
      else if (!SStrStrI(finddata.name,".MPQ")) {
        bCheckFiles = true;
        char currentpath[MAX_PATH];
        SStrPrintf(currentpath,"%s%s",directory,finddata.name);
        char relativepath[MAX_PATH];
        SStrCopySafe(relativepath,currentpath+strlen(basedirectory));
        char absolutepath[MAX_PATH];
        OsGetFullPathName(currentpath,absolutepath,MAX_PATH);
        printf("Checking file \"%s\"\t\t\t\r",relativepath);
        CheckFile(relativepath,absolutepath);
      }
      return true;
    },6,0);
}

//===========================================================================
void ProcessInputFilespec (char *filespec) {
  char *file;
  char filebuffer[MAX_PATH];
  file = filespec;
  while (strchr(file,':'))
    file = strchr(file,':')+1;
  while (strchr(file,'\\'))
    file = strchr(file,'\\')+1;
  if (!*file)
    return;



  SStrCopySafe(filebuffer,file);
  *file = 0;


  ProcessDirectory(filespec,filespec,filebuffer);

}


//===========================================================================
int bcMain (int argc, char **argv) {
  printf(sgszBanner);
  if (argc < 2) {
    printf("Usage: MOCHECK infile.mpq filespec1 [filespec2...]\n");
    return 1;
  }


  char dir[MAX_PATH] = "";
  OsGetCurrentDirectory(MAX_PATH,dir);
  SFileSetBasePath(dir);
  HSARCHIVE archive;
  char      archivename[MAX_PATH];
  strcpy(archivename,argv[1]);
  OsPathReplaceExtension(archivename,MAX_PATH,archivename,"mpq");
  if (!SFileOpenArchive(archivename,0,0,&archive)) {
    printf("Unable to open archive \"%s\"\n",archivename);
    return 1;
  }

  printf("Verifying archive \"%s\"\n",archivename);

  DWORD extendedresult;
  printf("Authentication returns: %s\n",archivename);
  SFileAuthenticateArchive(archive,&extendedresult);
  switch (extendedresult) {

    case SFILE_AUTH_UNABLETOAUTHENTICATE:
      printf("Unable to authenticate\n");
      break;

    case SFILE_AUTH_NOSIGNATURE:
      printf("Not signed\n");
      break;

    case SFILE_AUTH_BADSIGNATURE:
      printf("BAD SIGNATURE\n");
      break;

    case SFILE_AUTH_UNKNOWNSIGNATURE:
      printf("Unknown signature\n");
      break;

    case SFILE_AUTH_AUTHENTICBLIZZARD:
      printf("Authentic Blizzard file\n");
      break;

    default:
      printf("Unknown authentication result #%u\n",extendedresult);
      break;

  }

  for (int loop = 1; loop < argc; ++loop)
    ProcessInputFilespec(argv[loop]);


  SFileCloseArchive(archive);

  if (!bCheckFiles) {
    printf("\nNo files found to check!\n");
    return -1;
  }
  if (bSuccess)
    printf("\nArchive is valid!\n");
  else
    printf("\nArchive is NOT valid!\n");
  return 0;
}
