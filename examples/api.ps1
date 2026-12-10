param(
    [ValidateSet('GET','POST','PUT','PATCH','DELETE')][string]$Method = 'GET',
    [string]$Resource = '/status',
    [string]$Base = 'http://mpuw1801.local/api/v1',
    [string]$JsonFile,
    [string]$ETag
)
$ErrorActionPreference = 'Stop'
if (-not $Resource.StartsWith('/') -or $Resource.StartsWith('//')) { throw 'Use a resource path such as /status.' }
$apiToken = $env:MPUW1801_API_KEY
if (-not $apiToken) { $apiToken = $env:ESP_RELAY_API_KEY }
if (-not $apiToken) { throw 'Set MPUW1801_API_KEY to a key generated under Configure.' }
$requestHeaders = @{ Authorization = "Bearer $apiToken"; Accept = 'application/json' }
if ($ETag) { $requestHeaders['If-Match'] = $ETag }
$arguments = @{ Uri = $Base.TrimEnd('/') + $Resource; Method = $Method; Headers = $requestHeaders; MaximumRedirection = 0; TimeoutSec = 15; UseBasicParsing = $true }
if ($Method -in @('POST','PUT','PATCH')) {
    if (-not $JsonFile) { throw 'Use -JsonFile for JSON writes.' }
    $content = Get-Content -Raw -LiteralPath $JsonFile
    $null = ConvertFrom-Json -InputObject $content
    $arguments['Body'] = [Text.Encoding]::UTF8.GetBytes($content)
    $arguments['ContentType'] = 'application/json; charset=utf-8'
} elseif ($JsonFile) { throw 'GET and DELETE do not accept a body.' }
# No automatic retry or redirect: a lost write response requires reconciliation.
$response = Invoke-WebRequest @arguments
[PSCustomObject]@{
    Data = ConvertFrom-Json -InputObject $response.Content
    ETag = [string]$response.Headers['ETag']
    StatusCode = [int]$response.StatusCode
}
