//
//	The MIT License
//
//	Copyright (c) 2010 James E Beveridge
//
//	Permission is hereby granted, free of charge, to any person obtaining a copy
//	of this software and associated documentation files (the "Software"), to deal
//	in the Software without restriction, including without limitation the rights
//	to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//	copies of the Software, and to permit persons to whom the Software is
//	furnished to do so, subject to the following conditions:
//
//	The above copyright notice and this permission notice shall be included in
//	all copies or substantial portions of the Software.
//
//	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//	IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//	FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//	AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//	LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//	THE SOFTWARE.


//	This sample code is for my blog entry titled, "Understanding ReadDirectoryChangesW"
//	http://qualapps.blogspot.com/2010/05/understanding-readdirectorychangesw.html
//	See ReadMe.txt for overview information.


#include "stdafx.h"
#include "ReadDirectoryChanges.h"
#include "ReadDirectoryChangesPrivate.h"


// The namespace is a convenience to emphasize that these are internals
// interfaces.  The namespace can be safely removed if you need to.
namespace ReadDirectoryChangesPrivate
{

    ///////////////////////////////////////////////////////////////////////////
    // CReadChangesRequest

    CReadChangesRequest::CReadChangesRequest(CReadChangesServer* pServer, LPCTSTR sz, bool b, DWORD dw, DWORD size)
        : m_pServer(pServer),
        m_dwFilterFlags(dw),
        m_bIncludeChildren(b),
        m_wstrDirectory(sz)
    {
        // The hEvent member is not used when there is a completion
        // function, so it's ok to use it to point to the object.
        m_Overlapped.hEvent = this;

        m_Buffer.resize(size);
        m_BackupBuffer.resize(size);
    }


    CReadChangesRequest::~CReadChangesRequest()
    {
        // RequestTermination() must have been called successfully.
        _ASSERTE(m_hDirectory == nullptr);
    }


    bool CReadChangesRequest::OpenDirectory()
    {
        // Allow this routine to be called redundantly.
        if (m_hDirectory)
            return true;

        m_hDirectory = ::CreateFileW(
            m_wstrDirectory.c_str(),			// pointer to the file name
            FILE_LIST_DIRECTORY,                // access (read/write) mode
            FILE_SHARE_READ						// share mode
            | FILE_SHARE_WRITE
            | FILE_SHARE_DELETE,
            nullptr,                            // security descriptor
            OPEN_EXISTING,                      // how to create
            FILE_FLAG_BACKUP_SEMANTICS			// file attributes
            | FILE_FLAG_OVERLAPPED,
            nullptr);                           // file with attributes to copy

        if (m_hDirectory == INVALID_HANDLE_VALUE)
        {
            // Don't keep the invalid handle: the destructor asserts that
            // m_hDirectory is null, and there is nothing to close.
            m_hDirectory = nullptr;
            return false;
        }

        return true;
    }

    bool CReadChangesRequest::BeginRead()
    {
        DWORD dwBytes = 0;

        // This call needs to be reissued after every APC.
        const BOOL success = ::ReadDirectoryChangesW(
            m_hDirectory,						// handle to directory
            &m_Buffer[0],                       // read results buffer
            static_cast<DWORD>(m_Buffer.size()), // length of buffer
            m_bIncludeChildren,                 // monitoring option
            m_dwFilterFlags,                    // filter conditions
            &dwBytes,                           // bytes returned
            &m_Overlapped,                      // overlapped buffer
            &NotificationCompletion);           // completion routine

        return success != FALSE;
    }

    //static
    VOID CALLBACK CReadChangesRequest::NotificationCompletion(
        DWORD dwErrorCode,									// completion code
        DWORD dwNumberOfBytesTransfered,					// number of bytes transferred
        LPOVERLAPPED lpOverlapped)							// I/O information buffer
    {
        CReadChangesRequest* pBlock = (CReadChangesRequest*)lpOverlapped->hEvent;

        if (dwErrorCode == ERROR_OPERATION_ABORTED)
        {
            ::InterlockedDecrement(&pBlock->m_pServer->m_nOutstandingRequests);
            delete pBlock;
            return;
        }

        // The buffer was too small for the changes, so they were discarded.
        // The documentation signals that with a successful completion and no
        // data; ERROR_NOTIFY_ENUM_DIR means the same. Tell the caller, and
        // keep watching.
        if (dwErrorCode == ERROR_NOTIFY_ENUM_DIR
            || (dwErrorCode == ERROR_SUCCESS && dwNumberOfBytesTransfered == 0))
        {
            pBlock->m_pServer->m_pBase->SignalOverflow();
            if (!pBlock->BeginRead())
                pBlock->m_pServer->RemoveFailedRequest(pBlock);
            return;
        }

        // Any other error means the directory can't be watched any more, for
        // example ERROR_ACCESS_DENIED once it has been deleted. Stop watching
        // it, so that shutdown doesn't wait for a read that was never issued.
        if (dwErrorCode != ERROR_SUCCESS)
        {
            pBlock->m_pServer->RemoveFailedRequest(pBlock);
            return;
        }

        pBlock->BackupBuffer(dwNumberOfBytesTransfered);

        // Get the new read issued as fast as possible. The documentation
        // says that the original OVERLAPPED structure will not be used
        // again once the completion routine is called.
        const bool bReading = pBlock->BeginRead();

        pBlock->ProcessNotification();

        if (!bReading)
            pBlock->m_pServer->RemoveFailedRequest(pBlock);
    }

    std::wstring ExpandShortFileName(const std::wstring& path)
    {
        // If it could be a short filename, expand it.
        LPCWSTR wszFilename = PathFindFileNameW(path.c_str());
        const int len = lstrlenW(wszFilename);
        // The maximum length of an 8.3 filename is twelve, including the dot.
        if (len <= 12 && wcschr(wszFilename, L'~'))
        {
            // Convert to the long filename form. Unfortunately, this
            // does not work for deletions, so it's an imperfect fix.
            // If the buffer is too small, the function returns the size it
            // needs, including the terminating null, and the buffer is
            // undefined. Retry with a buffer of that size.
            std::vector<wchar_t> wbuf(MAX_PATH);
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                const DWORD rc = ::GetLongPathNameW(path.c_str(), wbuf.data(), static_cast<DWORD>(wbuf.size()));
                if (rc == 0)
                    break;
                if (rc < wbuf.size())
                    return std::wstring(wbuf.data(), rc);
                wbuf.resize(rc);
            }
        }
        return path;
    }

    void CReadChangesRequest::ProcessNotification()
    {
        BYTE* pBase = m_BackupBuffer.data();

        for (;;)
        {
            FILE_NOTIFY_INFORMATION& fni = (FILE_NOTIFY_INFORMATION&)*pBase;

            std::wstring wstrFilename(fni.FileName, fni.FileNameLength / sizeof(wchar_t));
            // Handle a trailing backslash, such as for a root directory.
            if (!m_wstrDirectory.empty() && m_wstrDirectory.back() != L'\\')
                wstrFilename = m_wstrDirectory + L"\\" + wstrFilename;
            else
                wstrFilename = m_wstrDirectory + wstrFilename;

            wstrFilename = ExpandShortFileName(wstrFilename);

            m_pServer->m_pBase->Push(fni.Action, wstrFilename);

            if (!fni.NextEntryOffset)
                break;
            pBase += fni.NextEntryOffset;
        };
    }

}
