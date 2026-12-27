using System.IO;

namespace SWGBModern.Core;

public static class Download
{
    /// <summary>
    /// Copies a download to a file. The client's own time limit ends with the headers, so a dead
    /// connection would hang here for good: it is given up after 30 seconds without any data.
    /// </summary>
    public static async Task Copy(Stream from, Stream to, Action<long> done, TimeSpan? quiet = null)
    {
        var buf = new byte[81920];
        long sum = 0;
        async Task<int> Next()
        {
            using var limit = new CancellationTokenSource(quiet ?? TimeSpan.FromSeconds(30));
            try { return await from.ReadAsync(buf, limit.Token); }
            catch (OperationCanceledException) { throw new IOException(T("The download stopped. Check your internet connection and try again.")); }
        }
        for (int n; (n = await Next()) > 0; done(sum += n)) await to.WriteAsync(buf.AsMemory(0, n));
    }
}
