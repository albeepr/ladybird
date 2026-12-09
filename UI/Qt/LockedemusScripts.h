/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Lockedemus: everyday. The reader-mode script includes Readability.js, Copyright (c) 2010 Arc90 Inc,
 * licensed under the Apache License, Version 2.0 (see UI/Qt/Readability-LICENSE.md).
 */

#pragma once

#include <AK/StringView.h>

namespace Ladybird {

static constexpr StringView READER_MODE_SCRIPT = R"LKDR((() => {
/*
 * Copyright (c) 2010 Arc90 Inc
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * This code is heavily based on Arc90's readability.js (1.7.1) script
 * available at: http://code.google.com/p/arc90labs-readability
 */

/**
 * Public constructor.
 * @param {HTMLDocument} doc     The document to parse.
 * @param {Object}       options The options object.
 */
function Readability(doc, options) {
  // In some older versions, people passed a URI as the first argument. Cope:
  if (options && options.documentElement) {
    doc = options;
    options = arguments[2];
  } else if (!doc || !doc.documentElement) {
    throw new Error(
      "First argument to Readability constructor should be a document object."
    );
  }
  options = options || {};

  this._doc = doc;
  this._docJSDOMParser = this._doc.firstChild.__JSDOMParser__;
  this._articleTitle = null;
  this._articleByline = null;
  this._articleDir = null;
  this._articleSiteName = null;
  this._attempts = [];
  this._metadata = {};

  // Configurable options
  this._debug = !!options.debug;
  this._maxElemsToParse =
    options.maxElemsToParse || this.DEFAULT_MAX_ELEMS_TO_PARSE;
  this._nbTopCandidates =
    options.nbTopCandidates || this.DEFAULT_N_TOP_CANDIDATES;
  this._charThreshold = options.charThreshold || this.DEFAULT_CHAR_THRESHOLD;
  this._classesToPreserve = this.CLASSES_TO_PRESERVE.concat(
    options.classesToPreserve || []
  );
  this._keepClasses = !!options.keepClasses;
  this._serializer =
    options.serializer ||
    function (el) {
      return el.innerHTML;
    };
  this._disableJSONLD = !!options.disableJSONLD;
  this._allowedVideoRegex = options.allowedVideoRegex || this.REGEXPS.videos;
  this._linkDensityModifier = options.linkDensityModifier || 0;

  // Start with all flags set
  this._flags =
    this.FLAG_STRIP_UNLIKELYS |
    this.FLAG_WEIGHT_CLASSES |
    this.FLAG_CLEAN_CONDITIONALLY;

  // Control whether log messages are sent to the console
  if (this._debug) {
    let logNode = function (node) {
      if (node.nodeType == node.TEXT_NODE) {
        return `${node.nodeName} ("${node.textContent}")`;
      }
      let attrPairs = Array.from(node.attributes || [], function (attr) {
        return `${attr.name}="${attr.value}"`;
      }).join(" ");
      return `<${node.localName} ${attrPairs}>`;
    };
    this.log = function () {
      if (typeof console !== "undefined") {
        let args = Array.from(arguments, arg => {
          if (arg && arg.nodeType == this.ELEMENT_NODE) {
            return logNode(arg);
          }
          return arg;
        });
        args.unshift("Reader: (Readability)");
        // eslint-disable-next-line no-console
        console.log(...args);
      } else if (typeof dump !== "undefined") {
        /* global dump */
        var msg = Array.prototype.map
          .call(arguments, function (x) {
            return x && x.nodeName ? logNode(x) : x;
          })
          .join(" ");
        dump("Reader: (Readability) " + msg + "\n");
      }
    };
  } else {
    this.log = function () {};
  }
}

Readability.prototype = {
  FLAG_STRIP_UNLIKELYS: 0x1,
  FLAG_WEIGHT_CLASSES: 0x2,
  FLAG_CLEAN_CONDITIONALLY: 0x4,

  // https://developer.mozilla.org/en-US/docs/Web/API/Node/nodeType
  ELEMENT_NODE: 1,
  TEXT_NODE: 3,

  // Max number of nodes supported by this parser. Default: 0 (no limit)
  DEFAULT_MAX_ELEMS_TO_PARSE: 0,

  // The number of top candidates to consider when analysing how
  // tight the competition is among candidates.
  DEFAULT_N_TOP_CANDIDATES: 5,

  // Element tags to score by default.
  DEFAULT_TAGS_TO_SCORE: "section,h2,h3,h4,h5,h6,p,td,pre"
    .toUpperCase()
    .split(","),

  // The default number of chars an article must have in order to return a result
  DEFAULT_CHAR_THRESHOLD: 500,

  // All of the regular expressions in use within readability.
  // Defined up here so we don't instantiate them repeatedly in loops.
  REGEXPS: {
    // NOTE: These two regular expressions are duplicated in
    // Readability-readerable.js. Please keep both copies in sync.
    unlikelyCandidates:
      /-ad-|ai2html|banner|breadcrumbs|combx|comment|community|cover-wrap|disqus|extra|footer|gdpr|header|legends|menu|related|remark|replies|rss|shoutbox|sidebar|skyscraper|social|sponsor|supplemental|ad-break|agegate|pagination|pager|popup|yom-remote/i,
    okMaybeItsACandidate:
      /and|article|body|column|content|main|mathjax|shadow/i,

    positive:
      /article|body|content|entry|hentry|h-entry|main|page|pagination|post|text|blog|story/i,
    negative:
      /-ad-|hidden|^hid$| hid$| hid |^hid |banner|combx|comment|com-|contact|footer|gdpr|masthead|media|meta|outbrain|promo|related|scroll|share|shoutbox|sidebar|skyscraper|sponsor|shopping|tags|widget/i,
    extraneous:
      /print|archive|comment|discuss|e[\-]?mail|share|reply|all|login|sign|single|utility/i,
    byline: /byline|author|dateline|writtenby|p-author/i,
    replaceFonts: /<(\/?)font[^>]*>/gi,
    normalize: /\s{2,}/g,
    videos:
      /\/\/(www\.)?((dailymotion|youtube|youtube-nocookie|player\.vimeo|v\.qq|bilibili|live.bilibili)\.com|(archive|upload\.wikimedia)\.org|player\.twitch\.tv)/i,
    shareElements: /(\b|_)(share|sharedaddy)(\b|_)/i,
    nextLink: /(next|weiter|continue|>([^\|]|$)|»([^\|]|$))/i,
    prevLink: /(prev|earl|old|new|<|«)/i,
    tokenize: /\W+/g,
    whitespace: /^\s*$/,
    hasContent: /\S$/,
    hashUrl: /^#.+/,
    srcsetUrl: /(\S+)(\s+[\d.]+[xw])?(\s*(?:,|$))/g,
    b64DataUrl: /^data:\s*([^\s;,]+)\s*;\s*base64\s*,/i,
    // Commas as used in Latin, Sindhi, Chinese and various other scripts.
    // see: https://en.wikipedia.org/wiki/Comma#Comma_variants
    commas: /\u002C|\u060C|\uFE50|\uFE10|\uFE11|\u2E41|\u2E34|\u2E32|\uFF0C/g,
    // See: https://schema.org/Article
    jsonLdArticleTypes:
      /^Article|AdvertiserContentArticle|NewsArticle|AnalysisNewsArticle|AskPublicNewsArticle|BackgroundNewsArticle|OpinionNewsArticle|ReportageNewsArticle|ReviewNewsArticle|Report|SatiricalArticle|ScholarlyArticle|MedicalScholarlyArticle|SocialMediaPosting|BlogPosting|LiveBlogPosting|DiscussionForumPosting|TechArticle|APIReference$/,
    // used to see if a node's content matches words commonly used for ad blocks or loading indicators
    adWords:
      /^(ad(vertising|vertisement)?|pub(licité)?|werb(ung)?|广告|Реклама|Anuncio)$/iu,
    loadingWords:
      /^((loading|正在加载|Загрузка|chargement|cargando)(…|\.\.\.)?)$/iu,
  },

  UNLIKELY_ROLES: [
    "menu",
    "menubar",
    "complementary",
    "navigation",
    "alert",
    "alertdialog",
    "dialog",
  ],

  DIV_TO_P_ELEMS: new Set([
    "BLOCKQUOTE",
    "DL",
    "DIV",
    "IMG",
    "OL",
    "P",
    "PRE",
    "TABLE",
    "UL",
  ]),

  ALTER_TO_DIV_EXCEPTIONS: ["DIV", "ARTICLE", "SECTION", "P", "OL", "UL"],

  PRESENTATIONAL_ATTRIBUTES: [
    "align",
    "background",
    "bgcolor",
    "border",
    "cellpadding",
    "cellspacing",
    "frame",
    "hspace",
    "rules",
    "style",
    "valign",
    "vspace",
  ],

  DEPRECATED_SIZE_ATTRIBUTE_ELEMS: ["TABLE", "TH", "TD", "HR", "PRE"],

  // The commented out elements qualify as phrasing content but tend to be
  // removed by readability when put into paragraphs, so we ignore them here.
  PHRASING_ELEMS: [
    // "CANVAS", "IFRAME", "SVG", "VIDEO",
    "ABBR",
    "AUDIO",
    "B",
    "BDO",
    "BR",
    "BUTTON",
    "CITE",
    "CODE",
    "DATA",
    "DATALIST",
    "DFN",
    "EM",
    "EMBED",
    "I",
    "IMG",
    "INPUT",
    "KBD",
    "LABEL",
    "MARK",
    "MATH",
    "METER",
    "NOSCRIPT",
    "OBJECT",
    "OUTPUT",
    "PROGRESS",
    "Q",
    "RUBY",
    "SAMP",
    "SCRIPT",
    "SELECT",
    "SMALL",
    "SPAN",
    "STRONG",
    "SUB",
    "SUP",
    "TEXTAREA",
    "TIME",
    "VAR",
    "WBR",
  ],

  // These are the classes that readability sets itself.
  CLASSES_TO_PRESERVE: ["page"],

  // These are the list of HTML entities that need to be escaped.
  HTML_ESCAPE_MAP: {
    lt: "<",
    gt: ">",
    amp: "&",
    quot: '"',
    apos: "'",
  },

  /**
   * Run any post-process modifications to article content as necessary.
   *
   * @param Element
   * @return void
   **/
  _postProcessContent(articleContent) {
    // Readability cannot open relative uris so we convert them to absolute uris.
    this._fixRelativeUris(articleContent);

    this._simplifyNestedElements(articleContent);

    if (!this._keepClasses) {
      // Remove classes.
      this._cleanClasses(articleContent);
    }
  },

  /**
   * Iterates over a NodeList, calls `filterFn` for each node and removes node
   * if function returned `true`.
   *
   * If function is not passed, removes all the nodes in node list.
   *
   * @param NodeList nodeList The nodes to operate on
   * @param Function filterFn the function to use as a filter
   * @return void
   */
  _removeNodes(nodeList, filterFn) {
    // Avoid ever operating on live node lists.
    if (this._docJSDOMParser && nodeList._isLiveNodeList) {
      throw new Error("Do not pass live node lists to _removeNodes");
    }
    for (var i = nodeList.length - 1; i >= 0; i--) {
      var node = nodeList[i];
      var parentNode = node.parentNode;
      if (parentNode) {
        if (!filterFn || filterFn.call(this, node, i, nodeList)) {
          parentNode.removeChild(node);
        }
      }
    }
  },

  /**
   * Iterates over a NodeList, and calls _setNodeTag for each node.
   *
   * @param NodeList nodeList The nodes to operate on
   * @param String newTagName the new tag name to use
   * @return void
   */
  _replaceNodeTags(nodeList, newTagName) {
    // Avoid ever operating on live node lists.
    if (this._docJSDOMParser && nodeList._isLiveNodeList) {
      throw new Error("Do not pass live node lists to _replaceNodeTags");
    }
    for (const node of nodeList) {
      this._setNodeTag(node, newTagName);
    }
  },

  /**
   * Iterate over a NodeList, which doesn't natively fully implement the Array
   * interface.
   *
   * For convenience, the current object context is applied to the provided
   * iterate function.
   *
   * @param  NodeList nodeList The NodeList.
   * @param  Function fn       The iterate function.
   * @return void
   */
  _forEachNode(nodeList, fn) {
    Array.prototype.forEach.call(nodeList, fn, this);
  },

  /**
   * Iterate over a NodeList, and return the first node that passes
   * the supplied test function
   *
   * For convenience, the current object context is applied to the provided
   * test function.
   *
   * @param  NodeList nodeList The NodeList.
   * @param  Function fn       The test function.
   * @return void
   */
  _findNode(nodeList, fn) {
    return Array.prototype.find.call(nodeList, fn, this);
  },

  /**
   * Iterate over a NodeList, return true if any of the provided iterate
   * function calls returns true, false otherwise.
   *
   * For convenience, the current object context is applied to the
   * provided iterate function.
   *
   * @param  NodeList nodeList The NodeList.
   * @param  Function fn       The iterate function.
   * @return Boolean
   */
  _someNode(nodeList, fn) {
    return Array.prototype.some.call(nodeList, fn, this);
  },

  /**
   * Iterate over a NodeList, return true if all of the provided iterate
   * function calls return true, false otherwise.
   *
   * For convenience, the current object context is applied to the
   * provided iterate function.
   *
   * @param  NodeList nodeList The NodeList.
   * @param  Function fn       The iterate function.
   * @return Boolean
   */
  _everyNode(nodeList, fn) {
    return Array.prototype.every.call(nodeList, fn, this);
  },

  _getAllNodesWithTag(node, tagNames) {
    if (node.querySelectorAll) {
      return node.querySelectorAll(tagNames.join(","));
    }
    return [].concat.apply(
      [],
      tagNames.map(function (tag) {
        var collection = node.getElementsByTagName(tag);
        return Array.isArray(collection) ? collection : Array.from(collection);
      })
    );
  },

  /**
   * Removes the class="" attribute from every element in the given
   * subtree, except those that match CLASSES_TO_PRESERVE and
   * the classesToPreserve array from the options object.
   *
   * @param Element
   * @return void
   */
  _cleanClasses(node) {
    var classesToPreserve = this._classesToPreserve;
    var className = (node.getAttribute("class") || "")
      .split(/\s+/)
      .filter(cls => classesToPreserve.includes(cls))
      .join(" ");

    if (className) {
      node.setAttribute("class", className);
    } else {
      node.removeAttribute("class");
    }

    for (node = node.firstElementChild; node; node = node.nextElementSibling) {
      this._cleanClasses(node);
    }
  },

  /**
   * Tests whether a string is a URL or not.
   *
   * @param {string} str The string to test
   * @return {boolean} true if str is a URL, false if not
   */
  _isUrl(str) {
    try {
      new URL(str);
      return true;
    } catch {
      return false;
    }
  },
  /**
   * Converts each <a> and <img> uri in the given element to an absolute URI,
   * ignoring #ref URIs.
   *
   * @param Element
   * @return void
   */
  _fixRelativeUris(articleContent) {
    var baseURI = this._doc.baseURI;
    var documentURI = this._doc.documentURI;
    function toAbsoluteURI(uri) {
      // Leave hash links alone if the base URI matches the document URI:
      if (baseURI == documentURI && uri.charAt(0) == "#") {
        return uri;
      }

      // Otherwise, resolve against base URI:
      try {
        return new URL(uri, baseURI).href;
      } catch (ex) {
        // Something went wrong, just return the original:
      }
      return uri;
    }

    var links = this._getAllNodesWithTag(articleContent, ["a"]);
    this._forEachNode(links, function (link) {
      var href = link.getAttribute("href");
      if (href) {
        // Remove links with javascript: URIs, since
        // they won't work after scripts have been removed from the page.
        if (href.indexOf("javascript:") === 0) {
          // if the link only contains simple text content, it can be converted to a text node
          if (
            link.childNodes.length === 1 &&
            link.childNodes[0].nodeType === this.TEXT_NODE
          ) {
            var text = this._doc.createTextNode(link.textContent);
            link.parentNode.replaceChild(text, link);
          } else {
            // if the link has multiple children, they should all be preserved
            var container = this._doc.createElement("span");
            while (link.firstChild) {
              container.appendChild(link.firstChild);
            }
            link.parentNode.replaceChild(container, link);
          }
        } else {
          link.setAttribute("href", toAbsoluteURI(href));
        }
      }
    });

    var medias = this._getAllNodesWithTag(articleContent, [
      "img",
      "picture",
      "figure",
      "video",
      "audio",
      "source",
    ]);

    this._forEachNode(medias, function (media) {
      var src = media.getAttribute("src");
      var poster = media.getAttribute("poster");
      var srcset = media.getAttribute("srcset");

      if (src) {
        media.setAttribute("src", toAbsoluteURI(src));
      }

      if (poster) {
        media.setAttribute("poster", toAbsoluteURI(poster));
      }

      if (srcset) {
        var newSrcset = srcset.replace(
          this.REGEXPS.srcsetUrl,
          function (_, p1, p2, p3) {
            return toAbsoluteURI(p1) + (p2 || "") + p3;
          }
        );

        media.setAttribute("srcset", newSrcset);
      }
    });
  },

  _simplifyNestedElements(articleContent) {
    var node = articleContent;

    while (node) {
      if (
        node.parentNode &&
        ["DIV", "SECTION"].includes(node.tagName) &&
        !(node.id && node.id.startsWith("readability"))
      ) {
        if (this._isElementWithoutContent(node)) {
          node = this._removeAndGetNext(node);
          continue;
        } else if (
          this._hasSingleTagInsideElement(node, "DIV") ||
          this._hasSingleTagInsideElement(node, "SECTION")
        ) {
          var child = node.children[0];
          for (var i = 0; i < node.attributes.length; i++) {
            child.setAttributeNode(node.attributes[i].cloneNode());
          }
          node.parentNode.replaceChild(child, node);
          node = child;
          continue;
        }
      }

      node = this._getNextNode(node);
    }
  },

  /**
   * Get the article title as an H1.
   *
   * @return string
   **/
  _getArticleTitle() {
    var doc = this._doc;
    var curTitle = "";
    var origTitle = "";

    try {
      curTitle = origTitle = doc.title.trim();

      // If they had an element with id "title" in their HTML
      if (typeof curTitle !== "string") {
        curTitle = origTitle = this._getInnerText(
          doc.getElementsByTagName("title")[0]
        );
      }
    } catch (e) {
      /* ignore exceptions setting the title. */
    }

    var titleHadHierarchicalSeparators = false;
    function wordCount(str) {
      return str.split(/\s+/).length;
    }

    // If there's a separator in the title, first remove the final part
    const titleSeparators = /\|\-–—\\\/>»/.source;
    if (new RegExp(`\\s[${titleSeparators}]\\s`).test(curTitle)) {
      titleHadHierarchicalSeparators = /\s[\\\/>»]\s/.test(curTitle);
      let allSeparators = Array.from(
        origTitle.matchAll(new RegExp(`\\s[${titleSeparators}]\\s`, "gi"))
      );
      curTitle = origTitle.substring(0, allSeparators.pop().index);

      // If the resulting title is too short, remove the first part instead:
      if (wordCount(curTitle) < 3) {
        curTitle = origTitle.replace(
          new RegExp(`^[^${titleSeparators}]*[${titleSeparators}]`, "gi"),
          ""
        );
      }
    } else if (curTitle.includes(": ")) {
      // Check if we have an heading containing this exact string, so we
      // could assume it's the full title.
      var headings = this._getAllNodesWithTag(doc, ["h1", "h2"]);
      var trimmedTitle = curTitle.trim();
      var match = this._someNode(headings, function (heading) {
        return heading.textContent.trim() === trimmedTitle;
      });

      // If we don't, let's extract the title out of the original title string.
      if (!match) {
        curTitle = origTitle.substring(origTitle.lastIndexOf(":") + 1);

        // If the title is now too short, try the first colon instead:
        if (wordCount(curTitle) < 3) {
          curTitle = origTitle.substring(origTitle.indexOf(":") + 1);
          // But if we have too many words before the colon there's something weird
          // with the titles and the H tags so let's just use the original title instead
        } else if (wordCount(origTitle.substr(0, origTitle.indexOf(":"))) > 5) {
          curTitle = origTitle;
        }
      }
    } else if (curTitle.length > 150 || curTitle.length < 15) {
      var hOnes = doc.getElementsByTagName("h1");

      if (hOnes.length === 1) {
        curTitle = this._getInnerText(hOnes[0]);
      }
    }

    curTitle = curTitle.trim().replace(this.REGEXPS.normalize, " ");
    // If we now have 4 words or fewer as our title, and either no
    // 'hierarchical' separators (\, /, > or ») were found in the original
    // title or we decreased the number of words by more than 1 word, use
    // the original title.
    var curTitleWordCount = wordCount(curTitle);
    if (
      curTitleWordCount <= 4 &&
      (!titleHadHierarchicalSeparators ||
        curTitleWordCount !=
          wordCount(
            origTitle.replace(new RegExp(`\\s[${titleSeparators}]\\s`, "g"), "")
          ) -
            1)
    ) {
      curTitle = origTitle;
    }

    return curTitle;
  },

  /**
   * Prepare the HTML document for readability to scrape it.
   * This includes things like stripping javascript, CSS, and handling terrible markup.
   *
   * @return void
   **/
  _prepDocument() {
    var doc = this._doc;

    // Remove all style tags in head
    this._removeNodes(this._getAllNodesWithTag(doc, ["style"]));

    if (doc.body) {
      this._replaceBrs(doc.body);
    }

    this._replaceNodeTags(this._getAllNodesWithTag(doc, ["font"]), "SPAN");
  },

  /**
   * Finds the next node, starting from the given node, and ignoring
   * whitespace in between. If the given node is an element, the same node is
   * returned.
   */
  _nextNode(node) {
    var next = node;
    while (
      next &&
      next.nodeType != this.ELEMENT_NODE &&
      this.REGEXPS.whitespace.test(next.textContent)
    ) {
      next = next.nextSibling;
    }
    return next;
  },

  /**
   * Replaces 2 or more successive <br> elements with a single <p>.
   * Whitespace between <br> elements are ignored. For example:
   *   <div>foo<br>bar<br> <br><br>abc</div>
   * will become:
   *   <div>foo<br>bar<p>abc</p></div>
   */
  _replaceBrs(elem) {
    this._forEachNode(this._getAllNodesWithTag(elem, ["br"]), function (br) {
      var next = br.nextSibling;

      // Whether 2 or more <br> elements have been found and replaced with a
      // <p> block.
      var replaced = false;

      // If we find a <br> chain, remove the <br>s until we hit another node
      // or non-whitespace. This leaves behind the first <br> in the chain
      // (which will be replaced with a <p> later).
      while ((next = this._nextNode(next)) && next.tagName == "BR") {
        replaced = true;
        var brSibling = next.nextSibling;
        next.remove();
        next = brSibling;
      }

      // If we removed a <br> chain, replace the remaining <br> with a <p>. Add
      // all sibling nodes as children of the <p> until we hit another <br>
      // chain.
      if (replaced) {
        var p = this._doc.createElement("p");
        br.parentNode.replaceChild(p, br);

        next = p.nextSibling;
        while (next) {
          // If we've hit another <br><br>, we're done adding children to this <p>.
          if (next.tagName == "BR") {
            var nextElem = this._nextNode(next.nextSibling);
            if (nextElem && nextElem.tagName == "BR") {
              break;
            }
          }

          if (!this._isPhrasingContent(next)) {
            break;
          }

          // Otherwise, make this node a child of the new <p>.
          var sibling = next.nextSibling;
          p.appendChild(next);
          next = sibling;
        }

        while (p.lastChild && this._isWhitespace(p.lastChild)) {
          p.lastChild.remove();
        }

        if (p.parentNode.tagName === "P") {
          this._setNodeTag(p.parentNode, "DIV");
        }
      }
    });
  },

  _setNodeTag(node, tag) {
    this.log("_setNodeTag", node, tag);
    if (this._docJSDOMParser) {
      node.localName = tag.toLowerCase();
      node.tagName = tag.toUpperCase();
      return node;
    }

    var replacement = node.ownerDocument.createElement(tag);
    while (node.firstChild) {
      replacement.appendChild(node.firstChild);
    }
    node.parentNode.replaceChild(replacement, node);
    if (node.readability) {
      replacement.readability = node.readability;
    }

    for (var i = 0; i < node.attributes.length; i++) {
      replacement.setAttributeNode(node.attributes[i].cloneNode());
    }
    return replacement;
  },

  /**
   * Prepare the article node for display. Clean out any inline styles,
   * iframes, forms, strip extraneous <p> tags, etc.
   *
   * @param Element
   * @return void
   **/
  _prepArticle(articleContent) {
    this._cleanStyles(articleContent);

    // Check for data tables before we continue, to avoid removing items in
    // those tables, which will often be isolated even though they're
    // visually linked to other content-ful elements (text, images, etc.).
    this._markDataTables(articleContent);

    this._fixLazyImages(articleContent);

    // Clean out junk from the article content
    this._cleanConditionally(articleContent, "form");
    this._cleanConditionally(articleContent, "fieldset");
    this._clean(articleContent, "object");
    this._clean(articleContent, "embed");
    this._clean(articleContent, "footer");
    this._clean(articleContent, "link");
    this._clean(articleContent, "aside");

    // Clean out elements with little content that have "share" in their id/class combinations from final top candidates,
    // which means we don't remove the top candidates even they have "share".

    var shareElementThreshold = this.DEFAULT_CHAR_THRESHOLD;

    this._forEachNode(articleContent.children, function (topCandidate) {
      this._cleanMatchedNodes(topCandidate, function (node, matchString) {
        return (
          this.REGEXPS.shareElements.test(matchString) &&
          node.textContent.length < shareElementThreshold
        );
      });
    });

    this._clean(articleContent, "iframe");
    this._clean(articleContent, "input");
    this._clean(articleContent, "textarea");
    this._clean(articleContent, "select");
    this._clean(articleContent, "button");
    this._cleanHeaders(articleContent);

    // Do these last as the previous stuff may have removed junk
    // that will affect these
    this._cleanConditionally(articleContent, "table");
    this._cleanConditionally(articleContent, "ul");
    this._cleanConditionally(articleContent, "div");

    // replace H1 with H2 as H1 should be only title that is displayed separately
    this._replaceNodeTags(
      this._getAllNodesWithTag(articleContent, ["h1"]),
      "h2"
    );

    // Remove extra paragraphs
    this._removeNodes(
      this._getAllNodesWithTag(articleContent, ["p"]),
      function (paragraph) {
        // At this point, nasty iframes have been removed; only embedded video
        // ones remain.
        var contentElementCount = this._getAllNodesWithTag(paragraph, [
          "img",
          "embed",
          "object",
          "iframe",
        ]).length;
        return (
          contentElementCount === 0 && !this._getInnerText(paragraph, false)
        );
      }
    );

    this._forEachNode(
      this._getAllNodesWithTag(articleContent, ["br"]),
      function (br) {
        var next = this._nextNode(br.nextSibling);
        if (next && next.tagName == "P") {
          br.remove();
        }
      }
    );

    // Remove single-cell tables
    this._forEachNode(
      this._getAllNodesWithTag(articleContent, ["table"]),
      function (table) {
        var tbody = this._hasSingleTagInsideElement(table, "TBODY")
          ? table.firstElementChild
          : table;
        if (this._hasSingleTagInsideElement(tbody, "TR")) {
          var row = tbody.firstElementChild;
          if (this._hasSingleTagInsideElement(row, "TD")) {
            var cell = row.firstElementChild;
            cell = this._setNodeTag(
              cell,
              this._everyNode(cell.childNodes, this._isPhrasingContent)
                ? "P"
                : "DIV"
            );
            table.parentNode.replaceChild(cell, table);
          }
        }
      }
    );
  },

  /**
   * Initialize a node with the readability object. Also checks the
   * className/id for special names to add to its score.
   *
   * @param Element
   * @return void
   **/
  _initializeNode(node) {
    node.readability = { contentScore: 0 };

    switch (node.tagName) {
      case "DIV":
        node.readability.contentScore += 5;
        break;

      case "PRE":
      case "TD":
      case "BLOCKQUOTE":
        node.readability.contentScore += 3;
        break;

      case "ADDRESS":
      case "OL":
      case "UL":
      case "DL":
      case "DD":
      case "DT":
      case "LI":
      case "FORM":
        node.readability.contentScore -= 3;
        break;

      case "H1":
      case "H2":
      case "H3":
      case "H4":
      case "H5":
      case "H6":
      case "TH":
        node.readability.contentScore -= 5;
        break;
    }

    node.readability.contentScore += this._getClassWeight(node);
  },

  _removeAndGetNext(node) {
    var nextNode = this._getNextNode(node, true);
    node.remove();
    return nextNode;
  },

  /**
   * Traverse the DOM from node to node, starting at the node passed in.
   * Pass true for the second parameter to indicate this node itself
   * (and its kids) are going away, and we want the next node over.
   *
   * Calling this in a loop will traverse the DOM depth-first.
   *
   * @param {Element} node
   * @param {boolean} ignoreSelfAndKids
   * @return {Element}
   */
  _getNextNode(node, ignoreSelfAndKids) {
    // First check for kids if those aren't being ignored
    if (!ignoreSelfAndKids && node.firstElementChild) {
      return node.firstElementChild;
    }
    // Then for siblings...
    if (node.nextElementSibling) {
      return node.nextElementSibling;
    }
    // And finally, move up the parent chain *and* find a sibling
    // (because this is depth-first traversal, we will have already
    // seen the parent nodes themselves).
    do {
      node = node.parentNode;
    } while (node && !node.nextElementSibling);
    return node && node.nextElementSibling;
  },

  // compares second text to first one
  // 1 = same text, 0 = completely different text
  // works the way that it splits both texts into words and then finds words that are unique in second text
  // the result is given by the lower length of unique parts
  _textSimilarity(textA, textB) {
    var tokensA = textA
      .toLowerCase()
      .split(this.REGEXPS.tokenize)
      .filter(Boolean);
    var tokensB = textB
      .toLowerCase()
      .split(this.REGEXPS.tokenize)
      .filter(Boolean);
    if (!tokensA.length || !tokensB.length) {
      return 0;
    }
    var uniqTokensB = tokensB.filter(token => !tokensA.includes(token));
    var distanceB = uniqTokensB.join(" ").length / tokensB.join(" ").length;
    return 1 - distanceB;
  },

  /**
   * Checks whether an element node contains a valid byline
   *
   * @param node {Element}
   * @param matchString {string}
   * @return boolean
   */
  _isValidByline(node, matchString) {
    var rel = node.getAttribute("rel");
    var itemprop = node.getAttribute("itemprop");
    var bylineLength = node.textContent.trim().length;

    return (
      (rel === "author" ||
        (itemprop && itemprop.includes("author")) ||
        this.REGEXPS.byline.test(matchString)) &&
      !!bylineLength &&
      bylineLength < 100
    );
  },

  _getNodeAncestors(node, maxDepth) {
    maxDepth = maxDepth || 0;
    var i = 0,
      ancestors = [];
    while (node.parentNode) {
      ancestors.push(node.parentNode);
      if (maxDepth && ++i === maxDepth) {
        break;
      }
      node = node.parentNode;
    }
    return ancestors;
  },

  /***
   * grabArticle - Using a variety of metrics (content score, classname, element types), find the content that is
   *         most likely to be the stuff a user wants to read. Then return it wrapped up in a div.
   *
   * @param page a document to run upon. Needs to be a full document, complete with body.
   * @return Element
   **/
  /* eslint-disable-next-line complexity */
  _grabArticle(page) {
    this.log("**** grabArticle ****");
    var doc = this._doc;
    var isPaging = page !== null;
    page = page ? page : this._doc.body;

    // We can't grab an article if we don't have a page!
    if (!page) {
      this.log("No body found in document. Abort.");
      return null;
    }

    var pageCacheHtml = page.innerHTML;

    while (true) {
      this.log("Starting grabArticle loop");
      var stripUnlikelyCandidates = this._flagIsActive(
        this.FLAG_STRIP_UNLIKELYS
      );

      // First, node prepping. Trash nodes that look cruddy (like ones with the
      // class name "comment", etc), and turn divs into P tags where they have been
      // used inappropriately (as in, where they contain no other block level elements.)
      var elementsToScore = [];
      var node = this._doc.documentElement;

      let shouldRemoveTitleHeader = true;

      while (node) {
        if (node.tagName === "HTML") {
          this._articleLang = node.getAttribute("lang");
        }

        var matchString = node.className + " " + node.id;

        if (!this._isProbablyVisible(node)) {
          this.log("Removing hidden node - " + matchString);
          node = this._removeAndGetNext(node);
          continue;
        }

        // User is not able to see elements applied with both "aria-modal = true" and "role = dialog"
        if (
          node.getAttribute("aria-modal") == "true" &&
          node.getAttribute("role") == "dialog"
        ) {
          node = this._removeAndGetNext(node);
          continue;
        }

        // If we don't have a byline yet check to see if this node is a byline; if it is store the byline and remove the node.
        if (
          !this._articleByline &&
          !this._metadata.byline &&
          this._isValidByline(node, matchString)
        ) {
          // Find child node matching [itemprop="name"] and use that if it exists for a more accurate author name byline
          var endOfSearchMarkerNode = this._getNextNode(node, true);
          var next = this._getNextNode(node);
          var itemPropNameNode = null;
          while (next && next != endOfSearchMarkerNode) {
            var itemprop = next.getAttribute("itemprop");
            if (itemprop && itemprop.includes("name")) {
              itemPropNameNode = next;
              break;
            } else {
              next = this._getNextNode(next);
            }
          }
          this._articleByline = (itemPropNameNode ?? node).textContent.trim();
          node = this._removeAndGetNext(node);
          continue;
        }

        if (shouldRemoveTitleHeader && this._headerDuplicatesTitle(node)) {
          this.log(
            "Removing header: ",
            node.textContent.trim(),
            this._articleTitle.trim()
          );
          shouldRemoveTitleHeader = false;
          node = this._removeAndGetNext(node);
          continue;
        }

        // Remove unlikely candidates
        if (stripUnlikelyCandidates) {
          if (
            this.REGEXPS.unlikelyCandidates.test(matchString) &&
            !this.REGEXPS.okMaybeItsACandidate.test(matchString) &&
            !this._hasAncestorTag(node, "table") &&
            !this._hasAncestorTag(node, "code") &&
            node.tagName !== "BODY" &&
            node.tagName !== "A"
          ) {
            this.log("Removing unlikely candidate - " + matchString);
            node = this._removeAndGetNext(node);
            continue;
          }

          if (this.UNLIKELY_ROLES.includes(node.getAttribute("role"))) {
            this.log(
              "Removing content with role " +
                node.getAttribute("role") +
                " - " +
                matchString
            );
            node = this._removeAndGetNext(node);
            continue;
          }
        }

        // Remove DIV, SECTION, and HEADER nodes without any content(e.g. text, image, video, or iframe).
        if (
          (node.tagName === "DIV" ||
            node.tagName === "SECTION" ||
            node.tagName === "HEADER" ||
            node.tagName === "H1" ||
            node.tagName === "H2" ||
            node.tagName === "H3" ||
            node.tagName === "H4" ||
            node.tagName === "H5" ||
            node.tagName === "H6") &&
          this._isElementWithoutContent(node)
        ) {
          node = this._removeAndGetNext(node);
          continue;
        }

        if (this.DEFAULT_TAGS_TO_SCORE.includes(node.tagName)) {
          elementsToScore.push(node);
        }

        // Turn all divs that don't have children block level elements into p's
        if (node.tagName === "DIV") {
          // Put phrasing content into paragraphs.
          var childNode = node.firstChild;
          while (childNode) {
            var nextSibling = childNode.nextSibling;
            if (this._isPhrasingContent(childNode)) {
              var fragment = doc.createDocumentFragment();
              // Collect all consecutive phrasing content into a fragment.
              do {
                nextSibling = childNode.nextSibling;
                fragment.appendChild(childNode);
                childNode = nextSibling;
              } while (childNode && this._isPhrasingContent(childNode));

              // Trim leading and trailing whitespace from the fragment.
              while (
                fragment.firstChild &&
                this._isWhitespace(fragment.firstChild)
              ) {
                fragment.firstChild.remove();
              }
              while (
                fragment.lastChild &&
                this._isWhitespace(fragment.lastChild)
              ) {
                fragment.lastChild.remove();
              }

              // If the fragment contains anything, wrap it in a paragraph and
              // insert it before the next non-phrasing node.
              if (fragment.firstChild) {
                var p = doc.createElement("p");
                p.appendChild(fragment);
                node.insertBefore(p, nextSibling);
              }
            }
            childNode = nextSibling;
          }

          // Sites like http://mobile.slate.com encloses each paragraph with a DIV
          // element. DIVs with only a P element inside and no text content can be
          // safely converted into plain P elements to avoid confusing the scoring
          // algorithm with DIVs with are, in practice, paragraphs.
          if (
            this._hasSingleTagInsideElement(node, "P") &&
            this._getLinkDensity(node) < 0.25
          ) {
            var newNode = node.children[0];
            node.parentNode.replaceChild(newNode, node);
            node = newNode;
            elementsToScore.push(node);
          } else if (!this._hasChildBlockElement(node)) {
            node = this._setNodeTag(node, "P");
            elementsToScore.push(node);
          }
        }
        node = this._getNextNode(node);
      }

      /**
       * Loop through all paragraphs, and assign a score to them based on how content-y they look.
       * Then add their score to their parent node.
       *
       * A score is determined by things like number of commas, class names, etc. Maybe eventually link density.
       **/
      var candidates = [];
      this._forEachNode(elementsToScore, function (elementToScore) {
        if (
          !elementToScore.parentNode ||
          typeof elementToScore.parentNode.tagName === "undefined"
        ) {
          return;
        }

        // If this paragraph is less than 25 characters, don't even count it.
        var innerText = this._getInnerText(elementToScore);
        if (innerText.length < 25) {
          return;
        }

        // Exclude nodes with no ancestor.
        var ancestors = this._getNodeAncestors(elementToScore, 5);
        if (ancestors.length === 0) {
          return;
        }

        var contentScore = 0;

        // Add a point for the paragraph itself as a base.
        contentScore += 1;

        // Add points for any commas within this paragraph.
        contentScore += innerText.split(this.REGEXPS.commas).length;

        // For every 100 characters in this paragraph, add another point. Up to 3 points.
        contentScore += Math.min(Math.floor(innerText.length / 100), 3);

        // Initialize and score ancestors.
        this._forEachNode(ancestors, function (ancestor, level) {
          if (
            !ancestor.tagName ||
            !ancestor.parentNode ||
            typeof ancestor.parentNode.tagName === "undefined"
          ) {
            return;
          }

          if (typeof ancestor.readability === "undefined") {
            this._initializeNode(ancestor);
            candidates.push(ancestor);
          }

          // Node score divider:
          // - parent:             1 (no division)
          // - grandparent:        2
          // - great grandparent+: ancestor level * 3
          if (level === 0) {
            var scoreDivider = 1;
          } else if (level === 1) {
            scoreDivider = 2;
          } else {
            scoreDivider = level * 3;
          }
          ancestor.readability.contentScore += contentScore / scoreDivider;
        });
      });

      // After we've calculated scores, loop through all of the possible
      // candidate nodes we found and find the one with the highest score.
      var topCandidates = [];
      for (var c = 0, cl = candidates.length; c < cl; c += 1) {
        var candidate = candidates[c];

        // Scale the final candidates score based on link density. Good content
        // should have a relatively small link density (5% or less) and be mostly
        // unaffected by this operation.
        var candidateScore =
          candidate.readability.contentScore *
          (1 - this._getLinkDensity(candidate));
        candidate.readability.contentScore = candidateScore;

        this.log("Candidate:", candidate, "with score " + candidateScore);

        for (var t = 0; t < this._nbTopCandidates; t++) {
          var aTopCandidate = topCandidates[t];

          if (
            !aTopCandidate ||
            candidateScore > aTopCandidate.readability.contentScore
          ) {
            topCandidates.splice(t, 0, candidate);
            if (topCandidates.length > this._nbTopCandidates) {
              topCandidates.pop();
            }
            break;
          }
        }
      }

      var topCandidate = topCandidates[0] || null;
      var neededToCreateTopCandidate = false;
      var parentOfTopCandidate;

      // If we still have no top candidate, just use the body as a last resort.
      // We also have to copy the body node so it is something we can modify.
      if (topCandidate === null || topCandidate.tagName === "BODY") {
        // Move all of the page's children into topCandidate
        topCandidate = doc.createElement("DIV");
        neededToCreateTopCandidate = true;
        // Move everything (not just elements, also text nodes etc.) into the container
        // so we even include text directly in the body:
        while (page.firstChild) {
          this.log("Moving child out:", page.firstChild);
          topCandidate.appendChild(page.firstChild);
        }

        page.appendChild(topCandidate);

        this._initializeNode(topCandidate);
      } else if (topCandidate) {
        // Find a better top candidate node if it contains (at least three) nodes which belong to `topCandidates` array
        // and whose scores are quite closed with current `topCandidate` node.
        var alternativeCandidateAncestors = [];
        for (var i = 1; i < topCandidates.length; i++) {
          if (
            topCandidates[i].readability.contentScore /
              topCandidate.readability.contentScore >=
            0.75
          ) {
            alternativeCandidateAncestors.push(
              this._getNodeAncestors(topCandidates[i])
            );
          }
        }
        var MINIMUM_TOPCANDIDATES = 3;
        if (alternativeCandidateAncestors.length >= MINIMUM_TOPCANDIDATES) {
          parentOfTopCandidate = topCandidate.parentNode;
          while (parentOfTopCandidate.tagName !== "BODY") {
            var listsContainingThisAncestor = 0;
            for (
              var ancestorIndex = 0;
              ancestorIndex < alternativeCandidateAncestors.length &&
              listsContainingThisAncestor < MINIMUM_TOPCANDIDATES;
              ancestorIndex++
            ) {
              listsContainingThisAncestor += Number(
                alternativeCandidateAncestors[ancestorIndex].includes(
                  parentOfTopCandidate
                )
              );
            }
            if (listsContainingThisAncestor >= MINIMUM_TOPCANDIDATES) {
              topCandidate = parentOfTopCandidate;
              break;
            }
            parentOfTopCandidate = parentOfTopCandidate.parentNode;
          }
        }
        if (!topCandidate.readability) {
          this._initializeNode(topCandidate);
        }

        // Because of our bonus system, parents of candidates might have scores
        // themselves. They get half of the node. There won't be nodes with higher
        // scores than our topCandidate, but if we see the score going *up* in the first
        // few steps up the tree, that's a decent sign that there might be more content
        // lurking in other places that we want to unify in. The sibling stuff
        // below does some of that - but only if we've looked high enough up the DOM
        // tree.
        parentOfTopCandidate = topCandidate.parentNode;
        var lastScore = topCandidate.readability.contentScore;
        // The scores shouldn't get too low.
        var scoreThreshold = lastScore / 3;
        while (parentOfTopCandidate.tagName !== "BODY") {
          if (!parentOfTopCandidate.readability) {
            parentOfTopCandidate = parentOfTopCandidate.parentNode;
            continue;
          }
          var parentScore = parentOfTopCandidate.readability.contentScore;
          if (parentScore < scoreThreshold) {
            break;
          }
          if (parentScore > lastScore) {
            // Alright! We found a better parent to use.
            topCandidate = parentOfTopCandidate;
            break;
          }
          lastScore = parentOfTopCandidate.readability.contentScore;
          parentOfTopCandidate = parentOfTopCandidate.parentNode;
        }

        // If the top candidate is the only child, use parent instead. This will help sibling
        // joining logic when adjacent content is actually located in parent's sibling node.
        parentOfTopCandidate = topCandidate.parentNode;
        while (
          parentOfTopCandidate.tagName != "BODY" &&
          parentOfTopCandidate.children.length == 1
        ) {
          topCandidate = parentOfTopCandidate;
          parentOfTopCandidate = topCandidate.parentNode;
        }
        if (!topCandidate.readability) {
          this._initializeNode(topCandidate);
        }
      }

      // Now that we have the top candidate, look through its siblings for content
      // that might also be related. Things like preambles, content split by ads
      // that we removed, etc.
      var articleContent = doc.createElement("DIV");
      if (isPaging) {
        articleContent.id = "readability-content";
      }

      var siblingScoreThreshold = Math.max(
        10,
        topCandidate.readability.contentScore * 0.2
      );
      // Keep potential top candidate's parent node to try to get text direction of it later.
      parentOfTopCandidate = topCandidate.parentNode;
      var siblings = parentOfTopCandidate.children;

      for (var s = 0, sl = siblings.length; s < sl; s++) {
        var sibling = siblings[s];
        var append = false;

        this.log(
          "Looking at sibling node:",
          sibling,
          sibling.readability
            ? "with score " + sibling.readability.contentScore
            : ""
        );
        this.log(
          "Sibling has score",
          sibling.readability ? sibling.readability.contentScore : "Unknown"
        );

        if (sibling === topCandidate) {
          append = true;
        } else {
          var contentBonus = 0;

          // Give a bonus if sibling nodes and top candidates have the example same classname
          if (
            sibling.className === topCandidate.className &&
            topCandidate.className !== ""
          ) {
            contentBonus += topCandidate.readability.contentScore * 0.2;
          }

          if (
            sibling.readability &&
            sibling.readability.contentScore + contentBonus >=
              siblingScoreThreshold
          ) {
            append = true;
          } else if (sibling.nodeName === "P") {
            var linkDensity = this._getLinkDensity(sibling);
            var nodeContent = this._getInnerText(sibling);
            var nodeLength = nodeContent.length;

            if (nodeLength > 80 && linkDensity < 0.25) {
              append = true;
            } else if (
              nodeLength < 80 &&
              nodeLength > 0 &&
              linkDensity === 0 &&
              nodeContent.search(/\.( |$)/) !== -1
            ) {
              append = true;
            }
          }
        }

        if (append) {
          this.log("Appending node:", sibling);

          if (!this.ALTER_TO_DIV_EXCEPTIONS.includes(sibling.nodeName)) {
            // We have a node that isn't a common block level element, like a form or td tag.
            // Turn it into a div so it doesn't get filtered out later by accident.
            this.log("Altering sibling:", sibling, "to div.");

            sibling = this._setNodeTag(sibling, "DIV");
          }

          articleContent.appendChild(sibling);
          // Fetch children again to make it compatible
          // with DOM parsers without live collection support.
          siblings = parentOfTopCandidate.children;
          // siblings is a reference to the children array, and
          // sibling is removed from the array when we call appendChild().
          // As a result, we must revisit this index since the nodes
          // have been shifted.
          s -= 1;
          sl -= 1;
        }
      }

      if (this._debug) {
        this.log("Article content pre-prep: " + articleContent.innerHTML);
      }
      // So we have all of the content that we need. Now we clean it up for presentation.
      this._prepArticle(articleContent);
      if (this._debug) {
        this.log("Article content post-prep: " + articleContent.innerHTML);
      }

      if (neededToCreateTopCandidate) {
        // We already created a fake div thing, and there wouldn't have been any siblings left
        // for the previous loop, so there's no point trying to create a new div, and then
        // move all the children over. Just assign IDs and class names here. No need to append
        // because that already happened anyway.
        topCandidate.id = "readability-page-1";
        topCandidate.className = "page";
      } else {
        var div = doc.createElement("DIV");
        div.id = "readability-page-1";
        div.className = "page";
        while (articleContent.firstChild) {
          div.appendChild(articleContent.firstChild);
        }
        articleContent.appendChild(div);
      }

      if (this._debug) {
        this.log("Article content after paging: " + articleContent.innerHTML);
      }

      var parseSuccessful = true;

      // Now that we've gone through the full algorithm, check to see if
      // we got any meaningful content. If we didn't, we may need to re-run
      // grabArticle with different flags set. This gives us a higher likelihood of
      // finding the content, and the sieve approach gives us a higher likelihood of
      // finding the -right- content.
      var textLength = this._getInnerText(articleContent, true).length;
      if (textLength < this._charThreshold) {
        parseSuccessful = false;
        // eslint-disable-next-line no-unsanitized/property
        page.innerHTML = pageCacheHtml;

        this._attempts.push({
          articleContent,
          textLength,
        });

        if (this._flagIsActive(this.FLAG_STRIP_UNLIKELYS)) {
          this._removeFlag(this.FLAG_STRIP_UNLIKELYS);
        } else if (this._flagIsActive(this.FLAG_WEIGHT_CLASSES)) {
          this._removeFlag(this.FLAG_WEIGHT_CLASSES);
        } else if (this._flagIsActive(this.FLAG_CLEAN_CONDITIONALLY)) {
          this._removeFlag(this.FLAG_CLEAN_CONDITIONALLY);
        } else {
          // No luck after removing flags, just return the longest text we found during the different loops
          this._attempts.sort(function (a, b) {
            return b.textLength - a.textLength;
          });

          // But first check if we actually have something
          if (!this._attempts[0].textLength) {
            return null;
          }

          articleContent = this._attempts[0].articleContent;
          parseSuccessful = true;
        }
      }

      if (parseSuccessful) {
        // Find out text direction from ancestors of final top candidate.
        var ancestors = [parentOfTopCandidate, topCandidate].concat(
          this._getNodeAncestors(parentOfTopCandidate)
        );
        this._someNode(ancestors, function (ancestor) {
          if (!ancestor.tagName) {
            return false;
          }
          var articleDir = ancestor.getAttribute("dir");
          if (articleDir) {
            this._articleDir = articleDir;
            return true;
          }
          return false;
        });
        return articleContent;
      }
    }
  },

  /**
   * Converts some of the common HTML entities in string to their corresponding characters.
   *
   * @param str {string} - a string to unescape.
   * @return string without HTML entity.
   */
  _unescapeHtmlEntities(str) {
    if (!str) {
      return str;
    }

    var htmlEscapeMap = this.HTML_ESCAPE_MAP;
    return str
      .replace(/&(quot|amp|apos|lt|gt);/g, function (_, tag) {
        return htmlEscapeMap[tag];
      })
      .replace(/&#(?:x([0-9a-f]+)|([0-9]+));/gi, function (_, hex, numStr) {
        var num = parseInt(hex || numStr, hex ? 16 : 10);

        // these character references are replaced by a conforming HTML parser
        if (num == 0 || num > 0x10ffff || (num >= 0xd800 && num <= 0xdfff)) {
          num = 0xfffd;
        }

        return String.fromCodePoint(num);
      });
  },

  /**
   * Try to extract metadata from JSON-LD object.
   * For now, only Schema.org objects of type Article or its subtypes are supported.
   * @return Object with any metadata that could be extracted (possibly none)
   */
  _getJSONLD(doc) {
    var scripts = this._getAllNodesWithTag(doc, ["script"]);

    var metadata;

    this._forEachNode(scripts, function (jsonLdElement) {
      if (
        !metadata &&
        jsonLdElement.getAttribute("type") === "application/ld+json"
      ) {
        try {
          // Strip CDATA markers if present
          var content = jsonLdElement.textContent.replace(
            /^\s*<!\[CDATA\[|\]\]>\s*$/g,
            ""
          );
          var parsed = JSON.parse(content);

          if (Array.isArray(parsed)) {
            parsed = parsed.find(it => {
              return (
                it["@type"] &&
                it["@type"].match(this.REGEXPS.jsonLdArticleTypes)
              );
            });
            if (!parsed) {
              return;
            }
          }

          var schemaDotOrgRegex = /^https?\:\/\/schema\.org\/?$/;
          var matches =
            (typeof parsed["@context"] === "string" &&
              parsed["@context"].match(schemaDotOrgRegex)) ||
            (typeof parsed["@context"] === "object" &&
              typeof parsed["@context"]["@vocab"] == "string" &&
              parsed["@context"]["@vocab"].match(schemaDotOrgRegex));

          if (!matches) {
            return;
          }

          if (!parsed["@type"] && Array.isArray(parsed["@graph"])) {
            parsed = parsed["@graph"].find(it => {
              return (it["@type"] || "").match(this.REGEXPS.jsonLdArticleTypes);
            });
          }

          if (
            !parsed ||
            !parsed["@type"] ||
            !parsed["@type"].match(this.REGEXPS.jsonLdArticleTypes)
          ) {
            return;
          }

          metadata = {};

          if (
            typeof parsed.name === "string" &&
            typeof parsed.headline === "string" &&
            parsed.name !== parsed.headline
          ) {
            // we have both name and headline element in the JSON-LD. They should both be the same but some websites like aktualne.cz
            // put their own name into "name" and the article title to "headline" which confuses Readability. So we try to check if either
            // "name" or "headline" closely matches the html title, and if so, use that one. If not, then we use "name" by default.

            var title = this._getArticleTitle();
            var nameMatches = this._textSimilarity(parsed.name, title) > 0.75;
            var headlineMatches =
              this._textSimilarity(parsed.headline, title) > 0.75;

            if (headlineMatches && !nameMatches) {
              metadata.title = parsed.headline;
            } else {
              metadata.title = parsed.name;
            }
          } else if (typeof parsed.name === "string") {
            metadata.title = parsed.name.trim();
          } else if (typeof parsed.headline === "string") {
            metadata.title = parsed.headline.trim();
          }
          if (parsed.author) {
            if (typeof parsed.author.name === "string") {
              metadata.byline = parsed.author.name.trim();
            } else if (
              Array.isArray(parsed.author) &&
              parsed.author[0] &&
              typeof parsed.author[0].name === "string"
            ) {
              metadata.byline = parsed.author
                .filter(function (author) {
                  return author && typeof author.name === "string";
                })
                .map(function (author) {
                  return author.name.trim();
                })
                .join(", ");
            }
          }
          if (typeof parsed.description === "string") {
            metadata.excerpt = parsed.description.trim();
          }
          if (parsed.publisher && typeof parsed.publisher.name === "string") {
            metadata.siteName = parsed.publisher.name.trim();
          }
          if (typeof parsed.datePublished === "string") {
            metadata.datePublished = parsed.datePublished.trim();
          }
        } catch (err) {
          this.log(err.message);
        }
      }
    });
    return metadata ? metadata : {};
  },

  /**
   * Attempts to get excerpt and byline metadata for the article.
   *
   * @param {Object} jsonld — object containing any metadata that
   * could be extracted from JSON-LD object.
   *
   * @return Object with optional "excerpt" and "byline" properties
   */
  _getArticleMetadata(jsonld) {
    var metadata = {};
    var values = {};
    var metaElements = this._doc.getElementsByTagName("meta");

    // property is a space-separated list of values
    var propertyPattern =
      /\s*(article|dc|dcterm|og|twitter)\s*:\s*(author|creator|description|published_time|title|site_name)\s*/gi;

    // name is a single value
    var namePattern =
      /^\s*(?:(dc|dcterm|og|twitter|parsely|weibo:(article|webpage))\s*[-\.:]\s*)?(author|creator|pub-date|description|title|site_name)\s*$/i;

    // Find description tags.
    this._forEachNode(metaElements, function (element) {
      var elementName = element.getAttribute("name");
      var elementProperty = element.getAttribute("property");
      var content = element.getAttribute("content");
      if (!content) {
        return;
      }
      var matches = null;
      var name = null;

      if (elementProperty) {
        matches = elementProperty.match(propertyPattern);
        if (matches) {
          // Convert to lowercase, and remove any whitespace
          // so we can match below.
          name = matches[0].toLowerCase().replace(/\s/g, "");
          // multiple authors
          values[name] = content.trim();
        }
      }
      if (!matches && elementName && namePattern.test(elementName)) {
        name = elementName;
        if (content) {
          // Convert to lowercase, remove any whitespace, and convert dots
          // to colons so we can match below.
          name = name.toLowerCase().replace(/\s/g, "").replace(/\./g, ":");
          values[name] = content.trim();
        }
      }
    });

    // get title
    metadata.title =
      jsonld.title ||
      values["dc:title"] ||
      values["dcterm:title"] ||
      values["og:title"] ||
      values["weibo:article:title"] ||
      values["weibo:webpage:title"] ||
      values.title ||
      values["twitter:title"] ||
      values["parsely-title"];

    if (!metadata.title) {
      metadata.title = this._getArticleTitle();
    }

    const articleAuthor =
      typeof values["article:author"] === "string" &&
      !this._isUrl(values["article:author"])
        ? values["article:author"]
        : undefined;

    // get author
    metadata.byline =
      jsonld.byline ||
      values["dc:creator"] ||
      values["dcterm:creator"] ||
      values.author ||
      values["parsely-author"] ||
      articleAuthor;

    // get description
    metadata.excerpt =
      jsonld.excerpt ||
      values["dc:description"] ||
      values["dcterm:description"] ||
      values["og:description"] ||
      values["weibo:article:description"] ||
      values["weibo:webpage:description"] ||
      values.description ||
      values["twitter:description"];

    // get site name
    metadata.siteName = jsonld.siteName || values["og:site_name"];

    // get article published time
    metadata.publishedTime =
      jsonld.datePublished ||
      values["article:published_time"] ||
      values["parsely-pub-date"] ||
      null;

    // in many sites the meta value is escaped with HTML entities,
    // so here we need to unescape it
    metadata.title = this._unescapeHtmlEntities(metadata.title);
    metadata.byline = this._unescapeHtmlEntities(metadata.byline);
    metadata.excerpt = this._unescapeHtmlEntities(metadata.excerpt);
    metadata.siteName = this._unescapeHtmlEntities(metadata.siteName);
    metadata.publishedTime = this._unescapeHtmlEntities(metadata.publishedTime);

    return metadata;
  },

  /**
   * Check if node is image, or if node contains exactly only one image
   * whether as a direct child or as its descendants.
   *
   * @param Element
   **/
  _isSingleImage(node) {
    while (node) {
      if (node.tagName === "IMG") {
        return true;
      }
      if (node.children.length !== 1 || node.textContent.trim() !== "") {
        return false;
      }
      node = node.children[0];
    }
    return false;
  },

  /**
   * Find all <noscript> that are located after <img> nodes, and which contain only one
   * <img> element. Replace the first image with the image from inside the <noscript> tag,
   * and remove the <noscript> tag. This improves the quality of the images we use on
   * some sites (e.g. Medium).
   *
   * @param Element
   **/
  _unwrapNoscriptImages(doc) {
    // Find img without source or attributes that might contains image, and remove it.
    // This is done to prevent a placeholder img is replaced by img from noscript in next step.
    var imgs = Array.from(doc.getElementsByTagName("img"));
    this._forEachNode(imgs, function (img) {
      for (var i = 0; i < img.attributes.length; i++) {
        var attr = img.attributes[i];
        switch (attr.name) {
          case "src":
          case "srcset":
          case "data-src":
          case "data-srcset":
            return;
        }

        if (/\.(jpg|jpeg|png|webp)/i.test(attr.value)) {
          return;
        }
      }

      img.remove();
    });

    // Next find noscript and try to extract its image
    var noscripts = Array.from(doc.getElementsByTagName("noscript"));
    this._forEachNode(noscripts, function (noscript) {
      // Parse content of noscript and make sure it only contains image
      if (!this._isSingleImage(noscript)) {
        return;
      }
      var tmp = doc.createElement("div");
      // We're running in the document context, and using unmodified
      // document contents, so doing this should be safe.
      // (Also we heavily discourage people from allowing script to
      // run at all in this document...)
      // eslint-disable-next-line no-unsanitized/property
      tmp.innerHTML = noscript.innerHTML;

      // If noscript has previous sibling and it only contains image,
      // replace it with noscript content. However we also keep old
      // attributes that might contains image.
      var prevElement = noscript.previousElementSibling;
      if (prevElement && this._isSingleImage(prevElement)) {
        var prevImg = prevElement;
        if (prevImg.tagName !== "IMG") {
          prevImg = prevElement.getElementsByTagName("img")[0];
        }

        var newImg = tmp.getElementsByTagName("img")[0];
        for (var i = 0; i < prevImg.attributes.length; i++) {
          var attr = prevImg.attributes[i];
          if (attr.value === "") {
            continue;
          }

          if (
            attr.name === "src" ||
            attr.name === "srcset" ||
            /\.(jpg|jpeg|png|webp)/i.test(attr.value)
          ) {
            if (newImg.getAttribute(attr.name) === attr.value) {
              continue;
            }

            var attrName = attr.name;
            if (newImg.hasAttribute(attrName)) {
              attrName = "data-old-" + attrName;
            }

            newImg.setAttribute(attrName, attr.value);
          }
        }

        noscript.parentNode.replaceChild(tmp.firstElementChild, prevElement);
      }
    });
  },

  /**
   * Removes script tags from the document.
   *
   * @param Element
   **/
  _removeScripts(doc) {
    this._removeNodes(this._getAllNodesWithTag(doc, ["script", "noscript"]));
  },

  /**
   * Check if this node has only whitespace and a single element with given tag
   * Returns false if the DIV node contains non-empty text nodes
   * or if it contains no element with given tag or more than 1 element.
   *
   * @param Element
   * @param string tag of child element
   **/
  _hasSingleTagInsideElement(element, tag) {
    // There should be exactly 1 element child with given tag
    if (element.children.length != 1 || element.children[0].tagName !== tag) {
      return false;
    }

    // And there should be no text nodes with real content
    return !this._someNode(element.childNodes, function (node) {
      return (
        node.nodeType === this.TEXT_NODE &&
        this.REGEXPS.hasContent.test(node.textContent)
      );
    });
  },

  _isElementWithoutContent(node) {
    return (
      node.nodeType === this.ELEMENT_NODE &&
      !node.textContent.trim().length &&
      (!node.children.length ||
        node.children.length ==
          node.getElementsByTagName("br").length +
            node.getElementsByTagName("hr").length)
    );
  },

  /**
   * Determine whether element has any children block level elements.
   *
   * @param Element
   */
  _hasChildBlockElement(element) {
    return this._someNode(element.childNodes, function (node) {
      return (
        this.DIV_TO_P_ELEMS.has(node.tagName) ||
        this._hasChildBlockElement(node)
      );
    });
  },

  /***
   * Determine if a node qualifies as phrasing content.
   * https://developer.mozilla.org/en-US/docs/Web/Guide/HTML/Content_categories#Phrasing_content
   **/
  _isPhrasingContent(node) {
    return (
      node.nodeType === this.TEXT_NODE ||
      this.PHRASING_ELEMS.includes(node.tagName) ||
      ((node.tagName === "A" ||
        node.tagName === "DEL" ||
        node.tagName === "INS") &&
        this._everyNode(node.childNodes, this._isPhrasingContent))
    );
  },

  _isWhitespace(node) {
    return (
      (node.nodeType === this.TEXT_NODE &&
        node.textContent.trim().length === 0) ||
      (node.nodeType === this.ELEMENT_NODE && node.tagName === "BR")
    );
  },

  /**
   * Get the inner text of a node - cross browser compatibly.
   * This also strips out any excess whitespace to be found.
   *
   * @param Element
   * @param Boolean normalizeSpaces (default: true)
   * @return string
   **/
  _getInnerText(e, normalizeSpaces) {
    normalizeSpaces =
      typeof normalizeSpaces === "undefined" ? true : normalizeSpaces;
    var textContent = e.textContent.trim();

    if (normalizeSpaces) {
      return textContent.replace(this.REGEXPS.normalize, " ");
    }
    return textContent;
  },

  /**
   * Get the number of times a string s appears in the node e.
   *
   * @param Element
   * @param string - what to split on. Default is ","
   * @return number (integer)
   **/
  _getCharCount(e, s) {
    s = s || ",";
    return this._getInnerText(e).split(s).length - 1;
  },

  /**
   * Remove the style attribute on every e and under.
   * TODO: Test if getElementsByTagName(*) is faster.
   *
   * @param Element
   * @return void
   **/
  _cleanStyles(e) {
    if (!e || e.tagName.toLowerCase() === "svg") {
      return;
    }

    // Remove `style` and deprecated presentational attributes
    for (var i = 0; i < this.PRESENTATIONAL_ATTRIBUTES.length; i++) {
      e.removeAttribute(this.PRESENTATIONAL_ATTRIBUTES[i]);
    }

    if (this.DEPRECATED_SIZE_ATTRIBUTE_ELEMS.includes(e.tagName)) {
      e.removeAttribute("width");
      e.removeAttribute("height");
    }

    var cur = e.firstElementChild;
    while (cur !== null) {
      this._cleanStyles(cur);
      cur = cur.nextElementSibling;
    }
  },

  /**
   * Get the density of links as a percentage of the content
   * This is the amount of text that is inside a link divided by the total text in the node.
   *
   * @param Element
   * @return number (float)
   **/
  _getLinkDensity(element) {
    var textLength = this._getInnerText(element).length;
    if (textLength === 0) {
      return 0;
    }

    var linkLength = 0;

    // XXX implement _reduceNodeList?
    this._forEachNode(element.getElementsByTagName("a"), function (linkNode) {
      var href = linkNode.getAttribute("href");
      var coefficient = href && this.REGEXPS.hashUrl.test(href) ? 0.3 : 1;
      linkLength += this._getInnerText(linkNode).length * coefficient;
    });

    return linkLength / textLength;
  },

  /**
   * Get an elements class/id weight. Uses regular expressions to tell if this
   * element looks good or bad.
   *
   * @param Element
   * @return number (Integer)
   **/
  _getClassWeight(e) {
    if (!this._flagIsActive(this.FLAG_WEIGHT_CLASSES)) {
      return 0;
    }

    var weight = 0;

    // Look for a special classname
    if (typeof e.className === "string" && e.className !== "") {
      if (this.REGEXPS.negative.test(e.className)) {
        weight -= 25;
      }

      if (this.REGEXPS.positive.test(e.className)) {
        weight += 25;
      }
    }

    // Look for a special ID
    if (typeof e.id === "string" && e.id !== "") {
      if (this.REGEXPS.negative.test(e.id)) {
        weight -= 25;
      }

      if (this.REGEXPS.positive.test(e.id)) {
        weight += 25;
      }
    }

    return weight;
  },

  /**
   * Clean a node of all elements of type "tag".
   * (Unless it's a youtube/vimeo video. People love movies.)
   *
   * @param Element
   * @param string tag to clean
   * @return void
   **/
  _clean(e, tag) {
    var isEmbed = ["object", "embed", "iframe"].includes(tag);

    this._removeNodes(this._getAllNodesWithTag(e, [tag]), function (element) {
      // Allow youtube and vimeo videos through as people usually want to see those.
      if (isEmbed) {
        // First, check the elements attributes to see if any of them contain youtube or vimeo
        for (var i = 0; i < element.attributes.length; i++) {
          if (this._allowedVideoRegex.test(element.attributes[i].value)) {
            return false;
          }
        }

        // For embed with <object> tag, check inner HTML as well.
        if (
          element.tagName === "object" &&
          this._allowedVideoRegex.test(element.innerHTML)
        ) {
          return false;
        }
      }

      return true;
    });
  },

  /**
   * Check if a given node has one of its ancestor tag name matching the
   * provided one.
   * @param  HTMLElement node
   * @param  String      tagName
   * @param  Number      maxDepth
   * @param  Function    filterFn a filter to invoke to determine whether this node 'counts'
   * @return Boolean
   */
  _hasAncestorTag(node, tagName, maxDepth, filterFn) {
    maxDepth = maxDepth || 3;
    tagName = tagName.toUpperCase();
    var depth = 0;
    while (node.parentNode) {
      if (maxDepth > 0 && depth > maxDepth) {
        return false;
      }
      if (
        node.parentNode.tagName === tagName &&
        (!filterFn || filterFn(node.parentNode))
      ) {
        return true;
      }
      node = node.parentNode;
      depth++;
    }
    return false;
  },

  /**
   * Return an object indicating how many rows and columns this table has.
   */
  _getRowAndColumnCount(table) {
    var rows = 0;
    var columns = 0;
    var trs = table.getElementsByTagName("tr");
    for (var i = 0; i < trs.length; i++) {
      var rowspan = trs[i].getAttribute("rowspan") || 0;
      if (rowspan) {
        rowspan = parseInt(rowspan, 10);
      }
      rows += rowspan || 1;

      // Now look for column-related info
      var columnsInThisRow = 0;
      var cells = trs[i].getElementsByTagName("td");
      for (var j = 0; j < cells.length; j++) {
        var colspan = cells[j].getAttribute("colspan") || 0;
        if (colspan) {
          colspan = parseInt(colspan, 10);
        }
        columnsInThisRow += colspan || 1;
      }
      columns = Math.max(columns, columnsInThisRow);
    }
    return { rows, columns };
  },

  /**
   * Look for 'data' (as opposed to 'layout') tables, for which we use
   * similar checks as
   * https://searchfox.org/mozilla-central/rev/f82d5c549f046cb64ce5602bfd894b7ae807c8f8/accessible/generic/TableAccessible.cpp#19
   */
  _markDataTables(root) {
    var tables = root.getElementsByTagName("table");
    for (var i = 0; i < tables.length; i++) {
      var table = tables[i];
      var role = table.getAttribute("role");
      if (role == "presentation") {
        table._readabilityDataTable = false;
        continue;
      }
      var datatable = table.getAttribute("datatable");
      if (datatable == "0") {
        table._readabilityDataTable = false;
        continue;
      }
      var summary = table.getAttribute("summary");
      if (summary) {
        table._readabilityDataTable = true;
        continue;
      }

      var caption = table.getElementsByTagName("caption")[0];
      if (caption && caption.childNodes.length) {
        table._readabilityDataTable = true;
        continue;
      }

      // If the table has a descendant with any of these tags, consider a data table:
      var dataTableDescendants = ["col", "colgroup", "tfoot", "thead", "th"];
      var descendantExists = function (tag) {
        return !!table.getElementsByTagName(tag)[0];
      };
      if (dataTableDescendants.some(descendantExists)) {
        this.log("Data table because found data-y descendant");
        table._readabilityDataTable = true;
        continue;
      }

      // Nested tables indicate a layout table:
      if (table.getElementsByTagName("table")[0]) {
        table._readabilityDataTable = false;
        continue;
      }

      var sizeInfo = this._getRowAndColumnCount(table);

      if (sizeInfo.columns == 1 || sizeInfo.rows == 1) {
        // single colum/row tables are commonly used for page layout purposes.
        table._readabilityDataTable = false;
        continue;
      }

      if (sizeInfo.rows >= 10 || sizeInfo.columns > 4) {
        table._readabilityDataTable = true;
        continue;
      }
      // Now just go by size entirely:
      table._readabilityDataTable = sizeInfo.rows * sizeInfo.columns > 10;
    }
  },

  /* convert images and figures that have properties like data-src into images that can be loaded without JS */
  _fixLazyImages(root) {
    this._forEachNode(
      this._getAllNodesWithTag(root, ["img", "picture", "figure"]),
      function (elem) {
        // In some sites (e.g. Kotaku), they put 1px square image as base64 data uri in the src attribute.
        // So, here we check if the data uri is too short, just might as well remove it.
        if (elem.src && this.REGEXPS.b64DataUrl.test(elem.src)) {
          // Make sure it's not SVG, because SVG can have a meaningful image in under 133 bytes.
          var parts = this.REGEXPS.b64DataUrl.exec(elem.src);
          if (parts[1] === "image/svg+xml") {
            return;
          }

          // Make sure this element has other attributes which contains image.
          // If it doesn't, then this src is important and shouldn't be removed.
          var srcCouldBeRemoved = false;
          for (var i = 0; i < elem.attributes.length; i++) {
            var attr = elem.attributes[i];
            if (attr.name === "src") {
              continue;
            }

            if (/\.(jpg|jpeg|png|webp)/i.test(attr.value)) {
              srcCouldBeRemoved = true;
              break;
            }
          }

          // Here we assume if image is less than 100 bytes (or 133 after encoded to base64)
          // it will be too small, therefore it might be placeholder image.
          if (srcCouldBeRemoved) {
            var b64starts = parts[0].length;
            var b64length = elem.src.length - b64starts;
            if (b64length < 133) {
              elem.removeAttribute("src");
            }
          }
        }

        // also check for "null" to work around https://github.com/jsdom/jsdom/issues/2580
        if (
          (elem.src || (elem.srcset && elem.srcset != "null")) &&
          !elem.className.toLowerCase().includes("lazy")
        ) {
          return;
        }

        for (var j = 0; j < elem.attributes.length; j++) {
          attr = elem.attributes[j];
          if (
            attr.name === "src" ||
            attr.name === "srcset" ||
            attr.name === "alt"
          ) {
            continue;
          }
          var copyTo = null;
          if (/\.(jpg|jpeg|png|webp)\s+\d/.test(attr.value)) {
            copyTo = "srcset";
          } else if (/^\s*\S+\.(jpg|jpeg|png|webp)\S*\s*$/.test(attr.value)) {
            copyTo = "src";
          }
          if (copyTo) {
            //if this is an img or picture, set the attribute directly
            if (elem.tagName === "IMG" || elem.tagName === "PICTURE") {
              elem.setAttribute(copyTo, attr.value);
            } else if (
              elem.tagName === "FIGURE" &&
              !this._getAllNodesWithTag(elem, ["img", "picture"]).length
            ) {
              //if the item is a <figure> that does not contain an image or picture, create one and place it inside the figure
              //see the nytimes-3 testcase for an example
              var img = this._doc.createElement("img");
              img.setAttribute(copyTo, attr.value);
              elem.appendChild(img);
            }
          }
        }
      }
    );
  },

  _getTextDensity(e, tags) {
    var textLength = this._getInnerText(e, true).length;
    if (textLength === 0) {
      return 0;
    }
    var childrenLength = 0;
    var children = this._getAllNodesWithTag(e, tags);
    this._forEachNode(
      children,
      child => (childrenLength += this._getInnerText(child, true).length)
    );
    return childrenLength / textLength;
  },

  /**
   * Clean an element of all tags of type "tag" if they look fishy.
   * "Fishy" is an algorithm based on content length, classnames, link density, number of images & embeds, etc.
   *
   * @return void
   **/
  _cleanConditionally(e, tag) {
    if (!this._flagIsActive(this.FLAG_CLEAN_CONDITIONALLY)) {
      return;
    }

    // Gather counts for other typical elements embedded within.
    // Traverse backwards so we can remove nodes at the same time
    // without effecting the traversal.
    //
    // TODO: Consider taking into account original contentScore here.
    this._removeNodes(this._getAllNodesWithTag(e, [tag]), function (node) {
      // First check if this node IS data table, in which case don't remove it.
      var isDataTable = function (t) {
        return t._readabilityDataTable;
      };

      var isList = tag === "ul" || tag === "ol";
      if (!isList) {
        var listLength = 0;
        var listNodes = this._getAllNodesWithTag(node, ["ul", "ol"]);
        this._forEachNode(
          listNodes,
          list => (listLength += this._getInnerText(list).length)
        );
        isList = listLength / this._getInnerText(node).length > 0.9;
      }

      if (tag === "table" && isDataTable(node)) {
        return false;
      }

      // Next check if we're inside a data table, in which case don't remove it as well.
      if (this._hasAncestorTag(node, "table", -1, isDataTable)) {
        return false;
      }

      if (this._hasAncestorTag(node, "code")) {
        return false;
      }

      // keep element if it has a data tables
      if (
        [...node.getElementsByTagName("table")].some(
          tbl => tbl._readabilityDataTable
        )
      ) {
        return false;
      }

      var weight = this._getClassWeight(node);

      this.log("Cleaning Conditionally", node);

      var contentScore = 0;

      if (weight + contentScore < 0) {
        return true;
      }

      if (this._getCharCount(node, ",") < 10) {
        // If there are not very many commas, and the number of
        // non-paragraph elements is more than paragraphs or other
        // ominous signs, remove the element.
        var p = node.getElementsByTagName("p").length;
        var img = node.getElementsByTagName("img").length;
        var li = node.getElementsByTagName("li").length - 100;
        var input = node.getElementsByTagName("input").length;
        var headingDensity = this._getTextDensity(node, [
          "h1",
          "h2",
          "h3",
          "h4",
          "h5",
          "h6",
        ]);

        var embedCount = 0;
        var embeds = this._getAllNodesWithTag(node, [
          "object",
          "embed",
          "iframe",
        ]);

        for (var i = 0; i < embeds.length; i++) {
          // If this embed has attribute that matches video regex, don't delete it.
          for (var j = 0; j < embeds[i].attributes.length; j++) {
            if (this._allowedVideoRegex.test(embeds[i].attributes[j].value)) {
              return false;
            }
          }

          // For embed with <object> tag, check inner HTML as well.
          if (
            embeds[i].tagName === "object" &&
            this._allowedVideoRegex.test(embeds[i].innerHTML)
          ) {
            return false;
          }

          embedCount++;
        }

        var innerText = this._getInnerText(node);

        // toss any node whose inner text contains nothing but suspicious words
        if (
          this.REGEXPS.adWords.test(innerText) ||
          this.REGEXPS.loadingWords.test(innerText)
        ) {
          return true;
        }

        var contentLength = innerText.length;
        var linkDensity = this._getLinkDensity(node);
        var textishTags = ["SPAN", "LI", "TD"].concat(
          Array.from(this.DIV_TO_P_ELEMS)
        );
        var textDensity = this._getTextDensity(node, textishTags);
        var isFigureChild = this._hasAncestorTag(node, "figure");

        // apply shadiness checks, then check for exceptions
        const shouldRemoveNode = () => {
          const errs = [];
          if (!isFigureChild && img > 1 && p / img < 0.5) {
            errs.push(`Bad p to img ratio (img=${img}, p=${p})`);
          }
          if (!isList && li > p) {
            errs.push(`Too many li's outside of a list. (li=${li} > p=${p})`);
          }
          if (input > Math.floor(p / 3)) {
            errs.push(`Too many inputs per p. (input=${input}, p=${p})`);
          }
          if (
            !isList &&
            !isFigureChild &&
            headingDensity < 0.9 &&
            contentLength < 25 &&
            (img === 0 || img > 2) &&
            linkDensity > 0
          ) {
            errs.push(
              `Suspiciously short. (headingDensity=${headingDensity}, img=${img}, linkDensity=${linkDensity})`
            );
          }
          if (
            !isList &&
            weight < 25 &&
            linkDensity > 0.2 + this._linkDensityModifier
          ) {
            errs.push(
              `Low weight and a little linky. (linkDensity=${linkDensity})`
            );
          }
          if (weight >= 25 && linkDensity > 0.5 + this._linkDensityModifier) {
            errs.push(
              `High weight and mostly links. (linkDensity=${linkDensity})`
            );
          }
          if ((embedCount === 1 && contentLength < 75) || embedCount > 1) {
            errs.push(
              `Suspicious embed. (embedCount=${embedCount}, contentLength=${contentLength})`
            );
          }
          if (img === 0 && textDensity === 0) {
            errs.push(
              `No useful content. (img=${img}, textDensity=${textDensity})`
            );
          }

          if (errs.length) {
            this.log("Checks failed", errs);
            return true;
          }

          return false;
        };

        var haveToRemove = shouldRemoveNode();

        // Allow simple lists of images to remain in pages
        if (isList && haveToRemove) {
          for (var x = 0; x < node.children.length; x++) {
            let child = node.children[x];
            // Don't filter in lists with li's that contain more than one child
            if (child.children.length > 1) {
              return haveToRemove;
            }
          }
          let li_count = node.getElementsByTagName("li").length;
          // Only allow the list to remain if every li contains an image
          if (img == li_count) {
            return false;
          }
        }
        return haveToRemove;
      }
      return false;
    });
  },

  /**
   * Clean out elements that match the specified conditions
   *
   * @param Element
   * @param Function determines whether a node should be removed
   * @return void
   **/
  _cleanMatchedNodes(e, filter) {
    var endOfSearchMarkerNode = this._getNextNode(e, true);
    var next = this._getNextNode(e);
    while (next && next != endOfSearchMarkerNode) {
      if (filter.call(this, next, next.className + " " + next.id)) {
        next = this._removeAndGetNext(next);
      } else {
        next = this._getNextNode(next);
      }
    }
  },

  /**
   * Clean out spurious headers from an Element.
   *
   * @param Element
   * @return void
   **/
  _cleanHeaders(e) {
    let headingNodes = this._getAllNodesWithTag(e, ["h1", "h2"]);
    this._removeNodes(headingNodes, function (node) {
      let shouldRemove = this._getClassWeight(node) < 0;
      if (shouldRemove) {
        this.log("Removing header with low class weight:", node);
      }
      return shouldRemove;
    });
  },

  /**
   * Check if this node is an H1 or H2 element whose content is mostly
   * the same as the article title.
   *
   * @param Element  the node to check.
   * @return boolean indicating whether this is a title-like header.
   */
  _headerDuplicatesTitle(node) {
    if (node.tagName != "H1" && node.tagName != "H2") {
      return false;
    }
    var heading = this._getInnerText(node, false);
    this.log("Evaluating similarity of header:", heading, this._articleTitle);
    return this._textSimilarity(this._articleTitle, heading) > 0.75;
  },

  _flagIsActive(flag) {
    return (this._flags & flag) > 0;
  },

  _removeFlag(flag) {
    this._flags = this._flags & ~flag;
  },

  _isProbablyVisible(node) {
    // Have to null-check node.style and node.className.includes to deal with SVG and MathML nodes.
    return (
      (!node.style || node.style.display != "none") &&
      (!node.style || node.style.visibility != "hidden") &&
      !node.hasAttribute("hidden") &&
      //check for "fallback-image" so that wikimedia math images are displayed
      (!node.hasAttribute("aria-hidden") ||
        node.getAttribute("aria-hidden") != "true" ||
        (node.className &&
          node.className.includes &&
          node.className.includes("fallback-image")))
    );
  },

  /**
   * Runs readability.
   *
   * Workflow:
   *  1. Prep the document by removing script tags, css, etc.
   *  2. Build readability's DOM tree.
   *  3. Grab the article content from the current dom tree.
   *  4. Replace the current DOM tree with the new one.
   *  5. Read peacefully.
   *
   * @return void
   **/
  parse() {
    // Avoid parsing too large documents, as per configuration option
    if (this._maxElemsToParse > 0) {
      var numTags = this._doc.getElementsByTagName("*").length;
      if (numTags > this._maxElemsToParse) {
        throw new Error(
          "Aborting parsing document; " + numTags + " elements found"
        );
      }
    }

    // Unwrap image from noscript
    this._unwrapNoscriptImages(this._doc);

    // Extract JSON-LD metadata before removing scripts
    var jsonLd = this._disableJSONLD ? {} : this._getJSONLD(this._doc);

    // Remove script tags from the document.
    this._removeScripts(this._doc);

    this._prepDocument();

    var metadata = this._getArticleMetadata(jsonLd);
    this._metadata = metadata;
    this._articleTitle = metadata.title;

    var articleContent = this._grabArticle();
    if (!articleContent) {
      return null;
    }

    this.log("Grabbed: " + articleContent.innerHTML);

    this._postProcessContent(articleContent);

    // If we haven't found an excerpt in the article's metadata, use the article's
    // first paragraph as the excerpt. This is used for displaying a preview of
    // the article's content.
    if (!metadata.excerpt) {
      var paragraphs = articleContent.getElementsByTagName("p");
      if (paragraphs.length) {
        metadata.excerpt = paragraphs[0].textContent.trim();
      }
    }

    var textContent = articleContent.textContent;
    return {
      title: this._articleTitle,
      byline: metadata.byline || this._articleByline,
      dir: this._articleDir,
      lang: this._articleLang,
      content: this._serializer(articleContent),
      textContent,
      length: textContent.length,
      excerpt: metadata.excerpt,
      siteName: metadata.siteName || this._articleSiteName,
      publishedTime: metadata.publishedTime,
    };
  },
};

if (typeof module === "object") {
  /* eslint-disable-next-line no-redeclare */
  /* global module */
  module.exports = Readability;
}

// Lockedemus reader mode. Runs after Mozilla's Readability (Apache License 2.0) in the same function.
const html = document.documentElement;
if (html.dataset.lockedemusReader === "on") {
    location.reload();
    return;
}
let article = null;
try {
    article = new Readability(document.cloneNode(true)).parse();
} catch (error) {
    article = null;
}
if (!article || !article.content || (article.textContent || "").trim().length < 200) {
    const note = document.createElement("div");
    note.textContent = "Reader mode isn't available on this page.";
    note.style.cssText = "position:fixed;top:16px;left:50%;transform:translateX(-50%);z-index:2147483647;" +
        "padding:10px 16px;border-radius:10px;background:#1c1e26;color:#fff;font:14px -apple-system,system-ui,sans-serif;" +
        "box-shadow:0 6px 24px rgba(0,0,0,.3)";
    document.body.appendChild(note);
    setTimeout(() => note.remove(), 2500);
    return;
}

for (const element of document.querySelectorAll('link[rel="stylesheet"], style'))
    element.remove();
for (const attribute of [...html.attributes])
    if (attribute.name !== "lang" && attribute.name !== "dir") html.removeAttribute(attribute.name);
html.dataset.lockedemusReader = "on";

const style = document.createElement("style");
style.textContent = `
    :root { color-scheme: light dark; --page: #faf8f3; --text: #1f1d1a; --muted: #6d675d; --link: #9a4f1c; }
    @media (prefers-color-scheme: dark) {
        :root { --page: #16171c; --text: #e7e4dd; --muted: #9b968c; --link: #e3a46f; }
    }
    html, body { margin: 0; background: var(--page); color: var(--text); }
    body { font: 20px/1.65 "New York", "Iowan Old Style", Georgia, serif; }
    .lkd-bar { position: sticky; top: 0; display: flex; justify-content: space-between; align-items: center;
        padding: 10px 20px; background: var(--page); border-bottom: 1px solid color-mix(in srgb, var(--muted) 25%, transparent);
        font: 13px -apple-system, system-ui, sans-serif; color: var(--muted); }
    .lkd-bar button { font: inherit; padding: 5px 12px; border-radius: 7px; border: 1px solid color-mix(in srgb, var(--muted) 40%, transparent);
        background: transparent; color: var(--text); cursor: pointer; }
    main { max-width: 680px; margin: 0 auto; padding: 40px 24px 120px; }
    h1.lkd-title { font-size: 2em; line-height: 1.2; margin: 0 0 12px; }
    .lkd-meta { color: var(--muted); font: 15px -apple-system, system-ui, sans-serif; margin-bottom: 36px; }
    main img, main video, main figure, main picture { max-width: 100%; height: auto; }
    main figure { margin: 1.5em 0; }
    main figcaption { color: var(--muted); font-size: 0.8em; }
    main a { color: var(--link); }
    main pre, main code { font-size: 0.85em; overflow-x: auto; }
    main blockquote { margin: 1em 0; padding-left: 1em; border-left: 3px solid color-mix(in srgb, var(--muted) 50%, transparent); color: var(--muted); }
`;
const title = document.createElement("title");
title.textContent = article.title || document.title;
document.head.replaceChildren(style, title);

const bar = document.createElement("div");
bar.className = "lkd-bar";
const label = document.createElement("span");
label.textContent = "Reader mode";
const exit = document.createElement("button");
exit.textContent = "Exit reader mode";
exit.addEventListener("click", () => location.reload());
bar.append(label, exit);

const main = document.createElement("main");
const heading = document.createElement("h1");
heading.className = "lkd-title";
heading.textContent = article.title || "";
const meta = document.createElement("div");
meta.className = "lkd-meta";
const minutes = Math.max(1, Math.round((article.textContent || "").split(/\s+/).length / 230));
meta.textContent = [article.byline, article.siteName || location.hostname, `${minutes} min read`].filter(Boolean).join(" · ");
const content = document.createElement("div");
content.innerHTML = article.content;
main.append(heading, meta, content);

for (const attribute of [...document.body.attributes])
    document.body.removeAttribute(attribute.name);
document.body.replaceChildren(bar, main);
window.scrollTo(0, 0);

})();
)LKDR"sv;

static constexpr StringView FORCE_DARK_SCRIPT = R"LKDR((() => {
    // Lockedemus: dark mode for websites. Pages that are already dark are left alone; light ones are inverted, with
    // pictures and videos turned back so they keep their real colors.
    const ID = "lockedemus-force-dark";
    if (document.getElementById(ID) || document.documentElement.dataset.lockedemusReader === "on") return;
    const parse = color => {
        const match = color && color.match(/rgba?\(([^)]+)\)/);
        if (!match) return null;
        const parts = match[1].split(/[\s,/]+/).filter(Boolean).map(parseFloat);
        if (parts.length >= 4 && parts[3] === 0) return null;
        return parts;
    };
    const background = (document.body && parse(getComputedStyle(document.body).backgroundColor))
        || parse(getComputedStyle(document.documentElement).backgroundColor) || [255, 255, 255];
    const luminance = (0.2126 * background[0] + 0.7152 * background[1] + 0.0722 * background[2]) / 255;
    if (luminance < 0.5) return;
    const style = document.createElement("style");
    style.id = ID;
    style.textContent = `
        html { filter: invert(0.92) hue-rotate(180deg) !important; background-color: #fff !important; }
        img, video, picture, canvas, iframe, embed, object, svg image, [style*="background-image"] {
            filter: invert(1) hue-rotate(180deg) !important;
        }`;
    (document.head || document.documentElement).appendChild(style);
})();
)LKDR"sv;

// Lockedemus: youtube.
static constexpr StringView YOUTUBE_TOOLS_SCRIPT = R"LKDR(/*
 * Copyright (c) 2026, Dexter Computers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Lockedemus YouTube tools: quality, wheel volume, cinema mode, snapshots, repeat, filters and page clean-up.
 * Everything stays in this browser: settings are kept in YouTube's own local storage on this Mac.
 */
(() => {
    if (!/(^|\.)youtube\.com$/.test(location.hostname))
        return;
    if (window.__lockedemusYouTube) {
        window.__lockedemusYouTube.refresh();
        return;
    }

    const KEY = "lockedemus-youtube-tools";
    const DEFAULTS = {
        quality: "hd1080",
        speed: 1,
        wheelVolume: true,
        volumeStep: 5,
        stopAutoplayNext: true,
        pauseOnOpen: false,
        autoTheater: false,
        expandDescription: true,
        night: false,
        hideComments: false,
        hideRelated: false,
        hideEndCards: true,
        hideShorts: false,
        cinema: false,
        cinemaGlow: "#7c5cff",
        cinemaGlowSize: 60,
        cinemaGlowStrength: 85,
        fillPlayer: false,
        focusHide: true,
        cinemaDim: 92,
        snapshotFormat: "png",
    };
    const S = Object.assign({}, DEFAULTS);
    try {
        Object.assign(S, JSON.parse(localStorage.getItem(KEY) || "{}"));
    } catch (e) {}
    const save = () => {
        try {
            localStorage.setItem(KEY, JSON.stringify(S));
        } catch (e) {}
    };

    const FILTERS_DEFAULT = { brightness: 100, contrast: 100, saturate: 100, grayscale: 0, sepia: 0, hue: 0, invert: 0 };
    const state = {
        videoId: null,
        loop: false,
        a: null,
        b: null,
        filters: Object.assign({}, FILTERS_DEFAULT),
        mirror: false,
        rotate: 0,
        qualityTries: 0,
        expanded: false,
        autonavDone: false,
        theaterDone: false,
        pauseUntil: 0,
        nightApplied: false,
        wheelAcc: 0,
    };

    const $ = (s, r = document) => r.querySelector(s);
    const player = () => document.getElementById("movie_player");
    const video = () => $("#movie_player video.html5-main-video") || $("#movie_player video") || $("video.html5-main-video");
    const isWatch = () => location.pathname === "/watch" || location.pathname.startsWith("/live/");

    function el(tag, attrs = {}, kids = []) {
        const e = document.createElement(tag);
        for (const [k, v] of Object.entries(attrs)) {
            if (k === "text")
                e.textContent = v;
            else if (k === "style")
                e.style.cssText = v;
            else if (k.startsWith("on") && typeof v === "function")
                e.addEventListener(k.slice(2), v);
            else if (v !== null && v !== undefined && v !== false)
                e.setAttribute(k, v === true ? "" : String(v));
        }
        for (const kid of kids)
            if (kid)
                e.appendChild(typeof kid === "string" ? document.createTextNode(kid) : kid);
        return e;
    }

    function icon(d) {
        const NS = "http://www.w3.org/2000/svg";
        const svg = document.createElementNS(NS, "svg");
        svg.setAttribute("viewBox", "-7 -7 38 38");
        svg.setAttribute("width", "100%");
        svg.setAttribute("height", "100%");
        const path = document.createElementNS(NS, "path");
        path.setAttribute("d", d);
        path.setAttribute("fill", "currentColor");
        path.setAttribute("fill-rule", "evenodd");
        svg.appendChild(path);
        return svg;
    }
    const ICONS = {
        tools: "M12 2.5a4.5 4.5 0 0 0-2.3 8.37L8.5 21h7l-1.2-10.13A4.5 4.5 0 0 0 12 2.5z",
        camera: "M9 4 7.5 6H5a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-2.5L15 4H9zm3 4.5a4.5 4.5 0 1 1 0 9 4.5 4.5 0 0 1 0-9zm0 2a2.5 2.5 0 1 0 0 5 2.5 2.5 0 0 0 0-5z",
        loop: "M7 7h10v3l4-4-4-4v3H5v6h2V7zm10 10H7v-3l-4 4 4 4v-3h12v-6h-2v4z",
        cinema: "M9 21h6v-1.5H9V21zm3-19a7 7 0 0 0-4 12.74V17a1 1 0 0 0 1 1h6a1 1 0 0 0 1-1v-2.26A7 7 0 0 0 12 2z",
    };

    // ------------------------------------------------------------------ Styles
    function ensureStyle() {
        if (document.getElementById("lkd-yt-style"))
            return;
        const css = `
html.lkd-hide-comments ytd-comments#comments, html.lkd-hide-comments #comments { display: none !important; }
html.lkd-hide-related #related, html.lkd-hide-related ytd-watch-next-secondary-results-renderer { display: none !important; }
html.lkd-hide-endcards .ytp-ce-element, html.lkd-hide-endcards .ytp-endscreen-content, html.lkd-hide-endcards .ytp-cards-teaser,
html.lkd-hide-endcards .ytp-cards-button, html.lkd-hide-endcards .iv-branding, html.lkd-hide-endcards .annotation { display: none !important; }
html.lkd-hide-shorts ytd-reel-shelf-renderer, html.lkd-hide-shorts ytd-rich-shelf-renderer[is-shorts],
html.lkd-hide-shorts ytd-guide-entry-renderer a[title="Shorts"], html.lkd-hide-shorts ytd-mini-guide-entry-renderer[aria-label="Shorts"] { display: none !important; }
#lkd-yt-glow { position: fixed; z-index: -1; pointer-events: none; display: none; border-radius: 8px; transition: box-shadow .2s linear; }
html.lkd-cinema #lkd-yt-glow { display: block; }
html.lkd-cinema #movie_player, html.lkd-cinema .html5-video-container, html.lkd-cinema #player-theater-container,
html.lkd-cinema #full-bleed-container, html.lkd-cinema ytd-player, html.lkd-cinema #ytd-player #container { background: transparent !important; }
html.lkd-focus #masthead-container { transform: translateY(-100%); transition: transform .25s ease, opacity .25s ease; }
html.lkd-focus.lkd-top-peek #masthead-container { transform: none; opacity: 1 !important; }
html.lkd-focus ytd-page-manager, html.lkd-focus #page-manager { margin-top: 0 !important; }
html.lkd-focus:not(.lkd-focus-open) ytd-watch-flexy #below, html.lkd-focus:not(.lkd-focus-open) ytd-watch-flexy #secondary { display: none !important; }
html.lkd-focus.lkd-focus-open #below, html.lkd-focus.lkd-focus-open #secondary { opacity: 1 !important; }
#lkd-yt-more { position: fixed; left: 50%; bottom: 18px; transform: translateX(-50%); z-index: 2250; display: none; opacity: 0;
  transition: opacity .3s ease; background: rgba(18, 14, 42, .88); color: #fff; border: 1px solid #6a4dff; border-radius: 20px;
  padding: 8px 18px; font: 600 13px -apple-system, system-ui, sans-serif; cursor: pointer; user-select: none; -webkit-user-select: none;
  box-shadow: 0 4px 18px rgba(0, 0, 0, .5); }
html.lkd-focus #lkd-yt-more { display: block; }
html.lkd-focus #lkd-yt-more.lkd-visible, html.lkd-focus.lkd-focus-open #lkd-yt-more { opacity: 1; }
#lkd-yt-more:hover { background: #3a2f85; }
html.lkd-fill #movie_player .html5-video-container { position: absolute !important; inset: 0 !important; width: 100% !important; height: 100% !important; }
html.lkd-fill #movie_player video.html5-main-video { left: 0 !important; top: 0 !important; width: 100% !important; height: 100% !important; object-fit: cover !important; }
html.lkd-cinema #masthead-container, html.lkd-cinema ytd-masthead, html.lkd-cinema #secondary, html.lkd-cinema #below,
html.lkd-cinema tp-yt-app-drawer, html.lkd-cinema ytd-mini-guide-renderer, html.lkd-cinema #chat-container {
  opacity: .1 !important; transition: opacity .35s; }
.lkd-yt-btn, #lkd-yt-panel button, #lkd-yt-osd { user-select: none; -webkit-user-select: none; }
html.lkd-cinema #masthead-container:hover, html.lkd-cinema ytd-masthead:hover, html.lkd-cinema #secondary:hover, html.lkd-cinema #below:hover,
html.lkd-cinema tp-yt-app-drawer:hover, html.lkd-cinema ytd-mini-guide-renderer:hover, html.lkd-cinema #chat-container:hover { opacity: .85 !important; }
html.lkd-cinema #cinematics, html.lkd-cinema #cinematics-container { display: none !important; }
.lkd-yt-btn { position: relative; color: #fff; opacity: .92; }
.lkd-yt-btn.lkd-on { color: #b69cff; opacity: 1; }
.lkd-yt-btn:hover { opacity: 1; }
#lkd-yt-osd { position: absolute; top: 12%; left: 50%; transform: translateX(-50%); background: rgba(10,8,30,.78); color: #fff;
  font: 600 18px -apple-system, system-ui, sans-serif; padding: 9px 18px; border-radius: 12px; z-index: 90; pointer-events: none;
  opacity: 0; transition: opacity .25s; border: 1px solid rgba(160,130,255,.5); }
#lkd-yt-panel { position: fixed; top: 64px; right: 16px; width: 330px; max-height: calc(100vh - 84px); overflow: auto; z-index: 2300;
  background: #121029; color: #ece9ff; border: 1px solid #5b44d6; border-radius: 14px; box-shadow: 0 12px 44px rgba(0,0,0,.6);
  font: 13px/1.4 -apple-system, system-ui, sans-serif; padding: 12px 14px 14px; }
#lkd-yt-panel h2 { font: 700 15px -apple-system, system-ui, sans-serif; margin: 0 0 6px; display: flex; align-items: center; justify-content: space-between; color: #fff; }
#lkd-yt-panel h3 { font: 600 11px -apple-system, system-ui, sans-serif; text-transform: uppercase; letter-spacing: .06em; color: #a998ff; margin: 14px 0 6px; }
#lkd-yt-panel label.lkd-row { display: flex; align-items: center; justify-content: space-between; gap: 10px; padding: 4px 0; cursor: pointer; }
#lkd-yt-panel input[type=checkbox] { width: 16px; height: 16px; accent-color: #7c5cff; }
#lkd-yt-panel select, #lkd-yt-panel input[type=color] { background: #1f1b44; color: #fff; border: 1px solid #4a3ba8; border-radius: 6px; padding: 2px 4px; font: inherit; }
#lkd-yt-panel input[type=range] { width: 140px; accent-color: #7c5cff; }
#lkd-yt-panel button.lkd-b { background: #2a2360; color: #fff; border: 1px solid #5b44d6; border-radius: 7px; padding: 5px 9px; font: inherit; cursor: pointer; margin: 2px 4px 2px 0; }
#lkd-yt-panel button.lkd-b:hover { background: #3a2f85; }
#lkd-yt-panel button.lkd-b.lkd-on { background: #6a4dff; }
#lkd-yt-panel .lkd-close { background: none; border: none; color: #bbb; font-size: 20px; cursor: pointer; line-height: 1; }
#lkd-yt-panel .lkd-note { color: #9b95c7; font-size: 12px; }
#lkd-yt-panel a { color: #b69cff; }
`;
        const style = el("style", { id: "lkd-yt-style" });
        style.textContent = css;
        (document.head || document.documentElement).appendChild(style);
    }

    // ------------------------------------------------------------------ On-screen display
    let osdTimer = null;
    function osd(text) {
        const p = player();
        if (!p)
            return;
        let box = document.getElementById("lkd-yt-osd");
        if (!box || box.parentNode !== p) {
            if (box)
                box.remove();
            box = el("div", { id: "lkd-yt-osd" });
            p.appendChild(box);
        }
        box.textContent = text;
        box.style.opacity = "1";
        clearTimeout(osdTimer);
        osdTimer = setTimeout(() => (box.style.opacity = "0"), 1100);
    }

    // ------------------------------------------------------------------ Quality, speed, volume
    const QORDER = ["tiny", "small", "medium", "large", "hd720", "hd1080", "hd1440", "hd2160", "hd2880", "highres"];
    function applyQuality() {
        if (S.quality === "auto")
            return true;
        const p = player();
        if (!p || typeof p.getAvailableQualityLevels !== "function")
            return false;
        let levels = [];
        try {
            levels = p.getAvailableQualityLevels().filter(q => q !== "auto");
        } catch (e) {}
        if (!levels.length)
            return false;
        const want = QORDER.indexOf(S.quality);
        const pick = levels.find(q => QORDER.indexOf(q) <= want) || levels[levels.length - 1];
        try {
            if (p.setPlaybackQualityRange)
                p.setPlaybackQualityRange(pick, pick);
        } catch (e) {}
        try {
            if (p.setPlaybackQuality)
                p.setPlaybackQuality(pick);
        } catch (e) {}
        return true;
    }

    function applySpeed() {
        const rate = Number(S.speed) || 1;
        const p = player();
        try {
            if (p && p.setPlaybackRate) {
                p.setPlaybackRate(rate);
                return;
            }
        } catch (e) {}
        const v = video();
        if (v)
            v.playbackRate = rate;
    }

    function getVolume() {
        const p = player();
        try {
            if (p && p.getVolume)
                return p.isMuted && p.isMuted() ? 0 : p.getVolume();
        } catch (e) {}
        const v = video();
        return v ? (v.muted ? 0 : Math.round(v.volume * 100)) : 0;
    }
    function setVolume(value) {
        const vol = Math.max(0, Math.min(100, Math.round(value)));
        const p = player();
        let done = false;
        try {
            if (p && p.setVolume) {
                p.setVolume(vol);
                if (vol > 0 && p.unMute)
                    p.unMute();
                if (vol === 0 && p.mute)
                    p.mute();
                done = true;
            }
        } catch (e) {}
        const v = video();
        if (!done && v) {
            v.volume = vol / 100;
            v.muted = vol === 0;
        }
        osd(vol === 0 ? "🔇 Muted" : `🔊 Volume ${vol}%`);
    }

    function onWheel(e) {
        if (!S.wheelVolume || e.ctrlKey || e.metaKey)
            return;
        if (e.target.closest && (e.target.closest("#lkd-yt-panel") || e.target.closest(".ytp-settings-menu") || e.target.closest(".ytp-panel")))
            return;
        e.preventDefault();
        e.stopPropagation();
        const unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? 400 : 1;
        state.wheelAcc += e.deltaY * unit;
        const threshold = 40;
        if (Math.abs(state.wheelAcc) < threshold)
            return;
        const steps = Math.trunc(state.wheelAcc / threshold);
        state.wheelAcc -= steps * threshold;
        setVolume(getVolume() - steps * (Number(S.volumeStep) || 5));
    }

    // ------------------------------------------------------------------ Snapshots, repeat, filters
    function snapshot() {
        const v = video();
        if (!v || !v.videoWidth) {
            osd("No video frame yet");
            return;
        }
        const c = document.createElement("canvas");
        const turned = state.rotate % 180 !== 0;
        c.width = turned ? v.videoHeight : v.videoWidth;
        c.height = turned ? v.videoWidth : v.videoHeight;
        const ctx = c.getContext("2d");
        try {
            ctx.filter = filterString() || "none";
        } catch (e) {}
        ctx.translate(c.width / 2, c.height / 2);
        if (state.rotate)
            ctx.rotate((state.rotate * Math.PI) / 180);
        if (state.mirror)
            ctx.scale(-1, 1);
        ctx.drawImage(v, -v.videoWidth / 2, -v.videoHeight / 2, v.videoWidth, v.videoHeight);
        const type = { png: "image/png", jpeg: "image/jpeg", webp: "image/webp" }[S.snapshotFormat] || "image/png";
        const title = (document.title || "YouTube").replace(/ - YouTube$/, "").replace(/[^\p{L}\p{N} _.-]+/gu, " ").trim().slice(0, 80) || "YouTube";
        const t = Math.floor(v.currentTime);
        const stamp = `${Math.floor(t / 3600)}h${String(Math.floor((t % 3600) / 60)).padStart(2, "0")}m${String(t % 60).padStart(2, "0")}s`;
        try {
            c.toBlob(blob => {
                if (!blob) {
                    osd("This video can't be captured");
                    return;
                }
                const ext = blob.type === "image/jpeg" ? "jpg" : blob.type === "image/webp" ? "webp" : "png";
                const url = URL.createObjectURL(blob);
                const a = el("a", { href: url, download: `${title} ${stamp}.${ext}`, style: "display:none" });
                document.body.appendChild(a);
                a.click();
                a.remove();
                setTimeout(() => URL.revokeObjectURL(url), 60000);
                osd("📷 Snapshot saved to Downloads");
            }, type, 0.95);
        } catch (e) {
            osd("This video can't be captured");
        }
    }

    function toggleLoop(force) {
        state.loop = typeof force === "boolean" ? force : !state.loop;
        const v = video();
        if (v)
            v.loop = state.loop;
        osd(state.loop ? "🔁 Repeat on" : "Repeat off");
        refreshButtons();
        refreshPanel();
    }

    function fmt(t) {
        if (t === null || t === undefined)
            return "–";
        t = Math.floor(t);
        const h = Math.floor(t / 3600), m = Math.floor((t % 3600) / 60), s = t % 60;
        return (h ? `${h}:${String(m).padStart(2, "0")}` : `${m}`) + `:${String(s).padStart(2, "0")}`;
    }

    function onTimeUpdate() {
        const v = video();
        if (!v || state.a === null || state.b === null || state.b <= state.a)
            return;
        if (v.currentTime >= state.b || v.currentTime < state.a - 1)
            v.currentTime = state.a;
    }

    function filterString() {
        const f = state.filters;
        const parts = [];
        if (f.brightness !== 100) parts.push(`brightness(${f.brightness}%)`);
        if (f.contrast !== 100) parts.push(`contrast(${f.contrast}%)`);
        if (f.saturate !== 100) parts.push(`saturate(${f.saturate}%)`);
        if (f.grayscale) parts.push(`grayscale(${f.grayscale}%)`);
        if (f.sepia) parts.push(`sepia(${f.sepia}%)`);
        if (f.hue) parts.push(`hue-rotate(${f.hue}deg)`);
        if (f.invert) parts.push(`invert(${f.invert}%)`);
        return parts.join(" ");
    }

    function applyVideoLook() {
        const v = video();
        if (!v)
            return;
        v.style.filter = filterString();
        const t = [];
        if (state.rotate) {
            t.push(`rotate(${state.rotate}deg)`);
            if (state.rotate % 180 !== 0 && v.videoWidth && v.videoHeight)
                t.push(`scale(${Math.min(v.videoHeight / v.videoWidth, v.videoWidth / v.videoHeight).toFixed(3)})`);
        }
        if (state.mirror)
            t.push("scaleX(-1)");
        v.style.transform = t.join(" ");
        v.loop = state.loop;
    }

    const PRESETS = {
        Normal: {},
        Vivid: { contrast: 112, saturate: 150 },
        Warm: { sepia: 25, saturate: 120 },
        Cool: { hue: 15, saturate: 110, brightness: 103 },
        Bright: { brightness: 125 },
        Cinema: { contrast: 120, saturate: 85, brightness: 95 },
        "B&W": { grayscale: 100 },
        Sepia: { sepia: 100 },
        Invert: { invert: 100 },
    };

    // ------------------------------------------------------------------ Cinema mode and page options
    function applyPage() {
        ensureStyle();
        const h = document.documentElement;
        h.classList.toggle("lkd-hide-comments", !!S.hideComments);
        h.classList.toggle("lkd-hide-related", !!S.hideRelated);
        h.classList.toggle("lkd-hide-endcards", !!S.hideEndCards);
        h.classList.toggle("lkd-hide-shorts", !!S.hideShorts);
        h.classList.toggle("lkd-fill", !!S.fillPlayer && isWatch());
        const flexy = $("ytd-watch-flexy");
        const wide = !!flexy && (flexy.hasAttribute("theater") || flexy.hasAttribute("full-bleed-player"));
        const focus = !!S.focusHide && isWatch() && (!!S.cinema || wide);
        if (h.classList.contains("lkd-focus") !== focus) {
            h.classList.toggle("lkd-focus", focus);
            if (!focus) {
                h.classList.remove("lkd-top-peek");
                h.classList.remove("lkd-focus-open");
            }
            // NB: Let the player re-measure itself for the space it gained or lost.
            setTimeout(() => window.dispatchEvent(new Event("resize")), 300);
        }
        applyFocusSpacing(focus, wide);
        if (focus && !document.getElementById("lkd-yt-more")) {
            const more = el("button", { id: "lkd-yt-more", onmousedown: e => e.preventDefault(), onclick: e => {
                e.preventDefault();
                toggleMoreVideos();
            } });
            document.body.appendChild(more);
        }
        const more = document.getElementById("lkd-yt-more");
        if (more)
            more.textContent = h.classList.contains("lkd-focus-open") ? "▴ Back to the video" : "▾ More videos";
        if (S.night) {
            if (!h.hasAttribute("dark")) {
                h.setAttribute("dark", "true");
                state.nightApplied = true;
            }
        } else if (state.nightApplied) {
            h.removeAttribute("dark");
            state.nightApplied = false;
        }
        const wantCinema = !!S.cinema && isWatch();
        h.classList.toggle("lkd-cinema", wantCinema);
        if (wantCinema) {
            // NB: The page goes near-black, everything but the player fades, and a glow of the chosen color sits behind
            //     the player (below everything in the page), so nothing ever covers the video.
            const dim = Math.max(0, Math.min(100, Number(S.cinemaDim) || 92));
            const rest = Math.max(0.03, 1 - dim / 100).toFixed(2);
            let style = document.getElementById("lkd-yt-cinema-style");
            if (!style || style.dataset.key !== rest) {
                if (!style) {
                    style = el("style", { id: "lkd-yt-cinema-style" });
                    (document.head || document.documentElement).appendChild(style);
                }
                style.dataset.key = rest;
                const clearParts = [" body", " ytd-app", " #content", " ytd-page-manager", " ytd-watch-flexy", " #columns", " #primary", " #primary-inner",
                    " #full-bleed-container", " #player-full-bleed-container", " #player-container-outer", " #player-container-inner", " #player-container", " #player"];
                const fadeParts = [" #masthead-container", " ytd-masthead", " #secondary", " #below", " tp-yt-app-drawer", " ytd-mini-guide-renderer", " #chat-container"];
                style.textContent = "html.lkd-cinema { background: #0a0a0c !important; }\n"
                    + clearParts.map(s => "html.lkd-cinema" + s).join(", ") + " { background: transparent !important; }\n"
                    + fadeParts.map(s => "html.lkd-cinema" + s).join(", ") + " { opacity: " + rest + " !important; }\n"
                    + fadeParts.map(s => "html.lkd-cinema" + s + ":hover").join(", ") + " { opacity: .85 !important; }\n";
            }
            if (!document.getElementById("lkd-yt-glow"))
                document.body.insertBefore(el("div", { id: "lkd-yt-glow" }), document.body.firstChild);
            positionGlow();
            if (!state.glowTimer)
                state.glowTimer = setInterval(positionGlow, 200);
        } else if (state.glowTimer) {
            clearInterval(state.glowTimer);
            state.glowTimer = null;
        }
    }

    // With the top bar hidden in cinema mode, keep room above (and in wide view, below) the video for the glow.
    function applyFocusSpacing(focus, wide) {
        let room = 0;
        if (focus && S.cinema && S.cinemaGlow !== "none") {
            const size = Math.max(0, Math.min(100, Number(S.cinemaGlowSize) || 0));
            const reach = 20 + size * 1.6 + size * 0.35;
            room = size ? Math.round(Math.min(140, Math.max(36, reach * 0.6))) : 0;
        }
        const bleedHeight = room && wide ? Math.max(240, window.innerHeight - 2 * room) : 0;
        const key = room + "/" + bleedHeight;
        if (key === state.spacingKey)
            return;
        state.spacingKey = key;
        const manager = $("ytd-page-manager") || document.getElementById("page-manager");
        if (manager) {
            if (room)
                manager.style.setProperty("margin-top", room + "px", "important");
            else
                manager.style.removeProperty("margin-top");
        }
        const bleed = document.getElementById("full-bleed-container");
        if (bleed) {
            for (const property of ["height", "max-height", "min-height"]) {
                if (bleedHeight)
                    bleed.style.setProperty(property, property === "min-height" ? "0" : bleedHeight + "px", "important");
                else
                    bleed.style.removeProperty(property);
            }
        }
        setTimeout(() => {
            window.dispatchEvent(new Event("resize"));
            positionGlow();
        }, 200);
    }

    // Opens what's under the video (related videos, description, comments) while the top bar stays hidden, or closes it.
    function toggleMoreVideos(force) {
        const h = document.documentElement;
        const open = typeof force === "boolean" ? force : !h.classList.contains("lkd-focus-open");
        h.classList.toggle("lkd-focus-open", open);
        const more = document.getElementById("lkd-yt-more");
        if (more)
            more.textContent = open ? "▴ Back to the video" : "▾ More videos";
        setTimeout(() => {
            if (open) {
                const target = $("ytd-watch-flexy[theater] #secondary") || $("ytd-watch-flexy #below") || $("ytd-watch-flexy #secondary");
                const top = target ? target.getBoundingClientRect().top + window.scrollY - 12 : window.innerHeight;
                window.scrollTo({ top, behavior: "smooth" });
            } else {
                window.scrollTo({ top: 0, behavior: "smooth" });
            }
            positionGlow();
        }, 120);
    }

    let moreTimer = null;
    function showMoreButton() {
        const more = document.getElementById("lkd-yt-more");
        if (!more)
            return;
        more.classList.add("lkd-visible");
        clearTimeout(moreTimer);
        moreTimer = setTimeout(() => {
            if (!more.matches(":hover"))
                more.classList.remove("lkd-visible");
        }, 2500);
    }

    function positionGlow() {
        const glow = document.getElementById("lkd-yt-glow");
        const p = player();
        if (!glow || !p)
            return;
        // NB: Around the picture itself, not the whole player, so a narrow video glows at its own edges instead of
        //     sitting between black bars.
        const pr = p.getBoundingClientRect();
        const v = video();
        const vr = v && !S.fillPlayer ? v.getBoundingClientRect() : null;
        const r = vr && vr.width > 0 && vr.height > 0 ? {
            left: Math.max(vr.left, pr.left), top: Math.max(vr.top, pr.top),
            width: Math.min(vr.right, pr.right) - Math.max(vr.left, pr.left), height: Math.min(vr.bottom, pr.bottom) - Math.max(vr.top, pr.top),
        } : pr;
        if (!r.width || !r.height || S.cinemaGlow === "none") {
            glow.style.boxShadow = "none";
            glow.style.background = "transparent";
            return;
        }
        const matchVideo = S.cinemaGlow === "video" && !state.ambientFailed;
        if (matchVideo)
            sampleVideoColors(v);
        const hex = /^#[0-9a-f]{6}$/i.test(S.cinemaGlow) ? S.cinemaGlow : "#7c5cff";
        const n = parseInt(hex.slice(1), 16);
        const rgba = a => `rgba(${(n >> 16) & 255}, ${(n >> 8) & 255}, ${n & 255}, ${a})`;
        const size = Math.max(0, Math.min(100, Number(S.cinemaGlowSize) || 0));
        const blur = Math.round(20 + size * 1.6);
        const spread = Math.round(size * 0.35);
        glow.style.left = r.left + "px";
        glow.style.top = r.top + "px";
        glow.style.width = r.width + "px";
        glow.style.height = r.height + "px";
        // NB: Black inside, so the color only ever shows outside the player's edges, even where the player is see-through.
        glow.style.background = "#000";
        const strength = Math.max(0, Math.min(100, Number(S.cinemaGlowStrength ?? 85))) / 100;
        if (!size || !strength) {
            glow.style.boxShadow = "none";
            return;
        }
        if (matchVideo && state.ambient) {
            // Each side glows in the colors along that edge of the picture.
            const a = state.ambient;
            const c = (rgb, alpha) => `rgba(${Math.round(rgb[0])}, ${Math.round(rgb[1])}, ${Math.round(rgb[2])}, ${alpha.toFixed(2)})`;
            const o = Math.round(blur * 0.45);
            glow.style.boxShadow = [
                `0 ${-o}px ${blur}px ${spread}px ${c(a.top, strength)}`,
                `${o}px 0 ${blur}px ${spread}px ${c(a.right, strength)}`,
                `0 ${o}px ${blur}px ${spread}px ${c(a.bottom, strength)}`,
                `${-o}px 0 ${blur}px ${spread}px ${c(a.left, strength)}`,
                `0 0 ${blur * 2.5}px ${spread * 2}px ${c(a.all, strength * 0.45)}`,
            ].join(", ");
            return;
        }
        glow.style.boxShadow = `0 0 ${blur}px ${spread}px ${rgba(strength.toFixed(2))}, 0 0 ${blur * 2.5}px ${spread * 2}px ${rgba((strength * 0.47).toFixed(2))}`;
    }

    // Reads the colors along the edges of the current frame from a tiny copy of it, and eases toward them.
    let ambientCanvas = null;
    function sampleVideoColors(v) {
        if (!v || !v.videoWidth || v.readyState < 2)
            return;
        const W = 32, H = 18;
        if (!ambientCanvas) {
            ambientCanvas = document.createElement("canvas");
            ambientCanvas.width = W;
            ambientCanvas.height = H;
        }
        let data;
        try {
            const ctx = ambientCanvas.getContext("2d", { willReadFrequently: true });
            ctx.drawImage(v, 0, 0, W, H);
            data = ctx.getImageData(0, 0, W, H).data;
        } catch (e) {
            state.ambientFailed = true;
            osd("This video's colors can't be read; using purple");
            return;
        }
        const average = (x0, y0, x1, y1) => {
            let r = 0, g = 0, b = 0, n = 0;
            for (let y = y0; y < y1; y++) {
                for (let x = x0; x < x1; x++) {
                    const i = (y * W + x) * 4;
                    r += data[i];
                    g += data[i + 1];
                    b += data[i + 2];
                    n++;
                }
            }
            return boost([r / n, g / n, b / n]);
        };
        const next = {
            top: average(0, 0, W, 4),
            bottom: average(0, H - 4, W, H),
            left: average(0, 0, 6, H),
            right: average(W - 6, 0, W, H),
            all: average(0, 0, W, H),
        };
        if (!state.ambient) {
            state.ambient = next;
            return;
        }
        const k = v.paused ? 1 : 0.4;
        for (const side of Object.keys(next))
            state.ambient[side] = state.ambient[side].map((value, i) => value + (next[side][i] - value) * k);
    }

    // Livelier, like a TV backlight: more saturation, and dark scenes still give a faint glow.
    function boost([r, g, b]) {
        const max = Math.max(r, g, b), min = Math.min(r, g, b);
        const mid = (max + min) / 2;
        const sat = 1.45;
        let out = [r, g, b].map(value => mid + (value - mid) * sat);
        const peak = Math.max(...out, 1);
        const target = Math.max(peak, 70);
        out = out.map(value => Math.max(0, Math.min(255, (value * target) / peak)));
        return out;
    }

    function clearSelection() {
        try {
            const selection = window.getSelection();
            if (selection && selection.rangeCount)
                selection.removeAllRanges();
        } catch (e) {}
    }

    function setOption(key, value, quiet) {
        S[key] = value;
        clearSelection();
        save();
        applyPage();
        if (key === "quality")
            applyQuality();
        if (key === "speed")
            applySpeed();
        if (key === "cinema")
            osd(value ? "💡 Cinema mode on" : "Cinema mode off");
        refreshButtons();
        if (!quiet)
            refreshPanel();
    }

    // ------------------------------------------------------------------ Player buttons
    function makeButton(id, label, iconPath, action) {
        return el("button", { id, class: "ytp-button lkd-yt-btn", title: label, "aria-label": label, onmousedown: e => {
            e.preventDefault();
            e.stopPropagation();
        }, onclick: e => {
            e.preventDefault();
            e.stopPropagation();
            action();
            clearSelection();
            setTimeout(clearSelection, 50);
        } }, [icon(iconPath)]);
    }

    function ensureButtons() {
        const controls = $("#movie_player .ytp-right-controls");
        if (!controls || document.getElementById("lkd-yt-buttons"))
            return;
        const box = el("span", { id: "lkd-yt-buttons", style: "display:inline-flex;height:100%;vertical-align:top" }, [
            makeButton("lkd-yt-snap", "Snapshot (save this frame)", ICONS.camera, snapshot),
            makeButton("lkd-yt-loop", "Repeat this video", ICONS.loop, () => toggleLoop()),
            makeButton("lkd-yt-cine", "Cinema mode", ICONS.cinema, () => setOption("cinema", !S.cinema)),
            makeButton("lkd-yt-tools", "Lockedemus YouTube tools", ICONS.tools, () => togglePanel()),
        ]);
        controls.insertBefore(box, controls.firstChild);
        refreshButtons();
    }

    function refreshButtons() {
        const set = (id, on) => {
            const b = document.getElementById(id);
            if (b)
                b.classList.toggle("lkd-on", !!on);
        };
        set("lkd-yt-loop", state.loop || (state.a !== null && state.b !== null));
        set("lkd-yt-cine", S.cinema);
        set("lkd-yt-tools", !!document.getElementById("lkd-yt-panel"));
    }

    // ------------------------------------------------------------------ Panel
    function checkbox(key, label) {
        const input = el("input", { type: "checkbox", onchange: e => setOption(key, e.target.checked) });
        input.checked = !!S[key];
        return el("label", { class: "lkd-row" }, [el("span", { text: label }), input]);
    }
    function select(key, label, options, numeric) {
        const s = el("select", { onchange: e => setOption(key, numeric ? Number(e.target.value) : e.target.value) },
            options.map(([value, text]) => el("option", { value, text })));
        s.value = String(S[key]);
        return el("label", { class: "lkd-row" }, [el("span", { text: label }), s]);
    }
    function slider(label, min, max, value, oninput) {
        const r = el("input", { type: "range", min, max, value, oninput: e => oninput(Number(e.target.value)) });
        return el("label", { class: "lkd-row" }, [el("span", { text: label }), r]);
    }
    function button(text, action, on) {
        return el("button", { class: "lkd-b" + (on ? " lkd-on" : ""), onclick: e => {
            e.preventDefault();
            action();
        } }, [text]);
    }

    function buildPanel() {
        const v = video();
        const filters = state.filters;
        const setFilter = (k, val) => {
            filters[k] = val;
            applyVideoLook();
        };
        return el("div", { id: "lkd-yt-panel", onwheel: e => e.stopPropagation() }, [
            el("h2", {}, [el("span", { text: "YouTube tools" }), el("button", { class: "lkd-close", title: "Close", onclick: () => togglePanel(false) }, ["×"])]),
            el("div", { class: "lkd-note", text: "Built into Lockedemus. Settings stay on this Mac." }),

            el("h3", { text: "Playback" }),
            select("quality", "Start videos in", [["highres", "Best available"], ["hd2160", "4K (2160p)"], ["hd1440", "1440p"], ["hd1080", "1080p HD"], ["hd720", "720p HD"], ["large", "480p"], ["medium", "360p"], ["small", "240p"], ["tiny", "144p"], ["auto", "YouTube decides"]]),
            select("speed", "Playback speed", [["0.5", "0.5×"], ["0.75", "0.75×"], ["1", "Normal"], ["1.25", "1.25×"], ["1.5", "1.5×"], ["1.75", "1.75×"], ["2", "2×"]], true),
            checkbox("wheelVolume", "Change volume with the scroll wheel over the video"),
            select("volumeStep", "Volume step", [["2", "2%"], ["5", "5%"], ["10", "10%"]], true),
            checkbox("stopAutoplayNext", "Don't play the next video automatically"),
            checkbox("pauseOnOpen", "Don't start videos until I press play"),
            checkbox("autoTheater", "Open videos in the wide (theater) view"),
            checkbox("fillPlayer", "Fill the player, no black bars (zooms in, trims the edges)"),

            el("h3", { text: "Cinema mode" }),
            checkbox("cinema", "Dark page with a glow around the video"),
            checkbox("focusHide", "Hide the top bar and everything under the video in cinema mode and wide view (move the mouse to the top to search)"),
            el("div", { class: "lkd-note", text: "Glow color" }),
            el("div", {}, [
                ...["#7c5cff", "#39ff6a", "#00e5ff", "#2f7bff", "#ff3b3b", "#ff9f1a", "#ffe23b", "#ff4fd8", "#ffffff"].map(color =>
                    el("button", { class: "lkd-b" + (S.cinemaGlow === color ? " lkd-on" : ""), title: color,
                        style: `width:24px;height:20px;padding:0;background:${color};${S.cinemaGlow === color ? "outline:2px solid #fff;" : ""}`,
                        onclick: () => setOption("cinemaGlow", color) })),
                button("🌈 Match the video", () => {
                    state.ambientFailed = false;
                    setOption("cinemaGlow", "video");
                }, S.cinemaGlow === "video"),
                button("No glow", () => setOption("cinemaGlow", "none"), S.cinemaGlow === "none"),
            ]),
            (() => {
                const c = el("input", { type: "color", value: /^#[0-9a-f]{6}$/i.test(S.cinemaGlow) ? S.cinemaGlow : "#7c5cff",
                    onchange: e => setOption("cinemaGlow", e.target.value) });
                return el("label", { class: "lkd-row" }, [el("span", { text: "Any color" }), c]);
            })(),
            slider("Glow size", 0, 100, S.cinemaGlowSize, val => setOption("cinemaGlowSize", val, true)),
            slider("Glow transparency", 0, 100, 100 - (S.cinemaGlowStrength ?? 85), val => setOption("cinemaGlowStrength", 100 - val, true)),
            slider("Darkness", 50, 100, S.cinemaDim, val => setOption("cinemaDim", val, true)),

            el("h3", { text: "Repeat" }),
            el("div", {}, [
                button(state.loop ? "Repeat whole video: on" : "Repeat whole video: off", () => toggleLoop(), state.loop),
            ]),
            el("div", { class: "lkd-note", text: `Repeat a part: from ${fmt(state.a)} to ${fmt(state.b)}` }),
            el("div", {}, [
                button("Set start here", () => {
                    if (v) state.a = v.currentTime;
                    refreshPanel();
                    refreshButtons();
                }),
                button("Set end here", () => {
                    if (v) state.b = v.currentTime;
                    if (v && state.a !== null && state.b > state.a) v.currentTime = state.a;
                    refreshPanel();
                    refreshButtons();
                }),
                button("Clear", () => {
                    state.a = state.b = null;
                    refreshPanel();
                    refreshButtons();
                }),
            ]),

            el("h3", { text: "Snapshot" }),
            select("snapshotFormat", "Save frames as", [["png", "PNG"], ["jpeg", "JPEG"], ["webp", "WebP"]]),
            el("div", {}, [button("Save this frame", snapshot)]),

            el("h3", { text: "Picture" }),
            el("div", {}, Object.keys(PRESETS).map(name => button(name, () => {
                state.filters = Object.assign({}, FILTERS_DEFAULT, PRESETS[name]);
                applyVideoLook();
                refreshPanel();
            }))),
            slider("Brightness", 30, 200, filters.brightness, val => setFilter("brightness", val)),
            slider("Contrast", 30, 200, filters.contrast, val => setFilter("contrast", val)),
            slider("Color", 0, 250, filters.saturate, val => setFilter("saturate", val)),
            el("div", {}, [
                button("Mirror", () => {
                    state.mirror = !state.mirror;
                    applyVideoLook();
                    refreshPanel();
                }, state.mirror),
                button("Rotate", () => {
                    state.rotate = (state.rotate + 90) % 360;
                    applyVideoLook();
                    refreshPanel();
                }, state.rotate !== 0),
                button("Reset picture", () => {
                    state.filters = Object.assign({}, FILTERS_DEFAULT);
                    state.mirror = false;
                    state.rotate = 0;
                    applyVideoLook();
                    refreshPanel();
                }),
            ]),

            el("h3", { text: "Page" }),
            checkbox("expandDescription", "Open the full video description"),
            checkbox("night", "Night mode (dark YouTube)"),
            checkbox("hideComments", "Hide comments"),
            checkbox("hideRelated", "Hide related videos"),
            checkbox("hideEndCards", "Hide end-screen cards and annotations"),
            checkbox("hideShorts", "Hide Shorts shelves"),

            el("h3", { text: "History" }),
            el("div", {}, [el("a", { href: "/feed/history", text: "View and delete your watch history" })]),
            el("div", { style: "margin-top:10px" }, [button("Restore default settings", () => {
                Object.assign(S, DEFAULTS);
                save();
                applyPage();
                applyQuality();
                applySpeed();
                refreshButtons();
                refreshPanel();
            })]),
        ]);
    }

    function togglePanel(force) {
        const existing = document.getElementById("lkd-yt-panel");
        const open = typeof force === "boolean" ? force : !existing;
        if (existing)
            existing.remove();
        if (open) {
            ensureStyle();
            (document.fullscreenElement || document.body).appendChild(buildPanel());
        }
        refreshButtons();
    }

    function refreshPanel() {
        const existing = document.getElementById("lkd-yt-panel");
        if (!existing)
            return;
        const scroll = existing.scrollTop;
        const parent = existing.parentNode;
        const next = buildPanel();
        parent.replaceChild(next, existing);
        next.scrollTop = scroll;
    }

    // ------------------------------------------------------------------ Per-video work
    function currentVideoId() {
        const p = player();
        try {
            if (p && p.getVideoData) {
                const id = p.getVideoData().video_id;
                if (id)
                    return id;
            }
        } catch (e) {}
        return new URLSearchParams(location.search).get("v");
    }

    function attachVideo() {
        const v = video();
        if (v && !v.__lkd) {
            v.__lkd = true;
            v.addEventListener("timeupdate", onTimeUpdate);
            v.addEventListener("playing", () => {
                if (S.pauseOnOpen && state.pauseUntil && Date.now() < state.pauseUntil) {
                    state.pauseUntil = 0;
                    v.pause();
                    osd("⏸ Press play to start");
                }
            });
            v.addEventListener("loadedmetadata", applyVideoLook);
        }
        const p = player();
        if (p && !p.__lkd) {
            p.__lkd = true;
            p.addEventListener("wheel", onWheel, { passive: false, capture: true });
        }
    }

    function onNewVideo(id) {
        state.videoId = id;
        state.qualityTries = 0;
        state.expanded = false;
        state.autonavDone = false;
        state.theaterDone = false;
        state.a = state.b = null;
        state.ambientFailed = false;
        state.ambient = null;
        state.spacingKey = null;
        if (document.documentElement.classList.contains("lkd-focus-open"))
            toggleMoreVideos(false);
        state.pauseUntil = Date.now() + 8000;
        const v = video();
        if (S.pauseOnOpen && v && !v.paused && v.currentTime < 5) {
            state.pauseUntil = 0;
            v.pause();
        }
        applySpeed();
        applyVideoLook();
        refreshButtons();
        refreshPanel();
    }

    function tick() {
        applyPage();
        if (!isWatch())
            return;
        attachVideo();
        ensureButtons();
        const id = currentVideoId();
        if (id && id !== state.videoId)
            onNewVideo(id);
        // NB: Keep setting it for the first few seconds, since the player can switch back while it starts.
        if (state.qualityTries < 15) {
            state.qualityTries++;
            if (applyQuality() && state.qualityTries >= 4)
                state.qualityTries = 99;
        }
        if (S.stopAutoplayNext && !state.autonavDone) {
            const toggle = $('.ytp-autonav-toggle-button[aria-checked="true"]');
            if (toggle) {
                toggle.click();
                state.autonavDone = true;
            } else if ($('.ytp-autonav-toggle-button[aria-checked="false"]')) {
                state.autonavDone = true;
            }
        }
        if (S.autoTheater && !state.theaterDone) {
            const flexy = $("ytd-watch-flexy");
            const size = $("#movie_player .ytp-size-button");
            if (flexy && size) {
                if (!flexy.hasAttribute("theater"))
                    size.click();
                state.theaterDone = true;
            }
        }
        if (S.expandDescription && !state.expanded) {
            const more = $("ytd-watch-metadata #description-inline-expander #expand") || $("ytd-watch-metadata tp-yt-paper-button#expand") || $("#description #expand");
            if (more && more.offsetParent !== null) {
                more.click();
                state.expanded = true;
            }
        }
    }

    document.addEventListener("keydown", e => {
        if (e.key === "Escape" && document.getElementById("lkd-yt-panel"))
            togglePanel(false);
    }, true);
    document.addEventListener("yt-navigate-finish", () => setTimeout(tick, 250));
    window.addEventListener("scroll", () => S.cinema && positionGlow(), { passive: true });
    window.addEventListener("resize", () => {
        if (document.documentElement.classList.contains("lkd-focus"))
            applyPage();
        if (S.cinema)
            positionGlow();
    });
    // With the top bar hidden, bring it back while the mouse is at the very top of the window.
    document.addEventListener("mousemove", e => {
        const h = document.documentElement;
        if (!h.classList.contains("lkd-focus"))
            return;
        showMoreButton();
        if (e.clientY <= 8)
            h.classList.add("lkd-top-peek");
        else if (e.clientY > 90 && !(e.target.closest && e.target.closest("#masthead-container, ytd-searchbox, tp-yt-iron-dropdown, ytd-popup-container")))
            h.classList.remove("lkd-top-peek");
    }, { passive: true });
    setInterval(tick, 1000);
    tick();

    window.__lockedemusYouTube = { refresh: tick, togglePanel, snapshot, toggleLoop };
})();
)LKDR"sv;

}
