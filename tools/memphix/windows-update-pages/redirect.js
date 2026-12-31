var UA = navigator.userAgent.toLowerCase();
var isIE5or6 = ((UA.indexOf("msie 5") > 0) || (UA.indexOf("msie 6") > 0));
var isUnsupported = ((UA.indexOf("; mspie") != -1) || (UA.indexOf("opera") != -1));

if(isIE5or6 && !isUnsupported)
{
    if((UA.indexOf("windows nt 5.1") > 0))
    {
        window.location.href = "http://v4.windowsupdaterestored.com" + location.search;
    }
    else if((UA.indexOf("windows 95") > 0) || 
            (UA.indexOf("windows 98") > 0) || 
            (UA.indexOf("windows nt") > 0) || 
            (UA.indexOf("windows 9x 4.90") > 0) ||
			(UA.indexOf("windows nt 5.0") > 0))
    {
        if(curSite == 3)
        {
            if(UA.indexOf("windows 95") > 0)
            {
                window.location.href = "Static_w95/V31site/default.htm" + location.search;
            }
			else
			{
				window.location.href = "R1150/V31site/default.htm" + location.search;
			}
        }
    }
}